#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <libgen.h>
#include <errno.h>
#include "include/protocol.h"

static char dir_path[512]; // diretório onde arquivos serão armazenados
#define MAX_SESSIONS 1000  // Capacidade máxima do dicionário/qtd de arquivos que servidor suporta

// Contexto de uma Sessão
typedef struct info_sessions {
    char id_sessao[256];            // file_name
    uint64_t owner_id;              // Identificador do cliente dono
    uint32_t offset;                // acumulo de bytes lidos para facilitar escrita/sincr com cliente
    int fd;                         // file descriptor

    uint32_t next_seq_esperado;     // Stop-wait
    pacote_dados_t pacote_atual;    // bytes brutos do pacote
    bool pacote_pendente;           // flag indicando novo pacote

    struct sockaddr_in cliente_addr;
    socklen_t cliente_len;

    // Sincronizacao individual da sessão
    pthread_mutex_t mutex_pacote;
    pthread_cond_t condition;

    pthread_t thread;
} info_sessions_t;

//Var globais
pthread_mutex_t mutex_dict_filesCompleted = PTHREAD_MUTEX_INITIALIZER;
int server_sockfd;

typedef struct {
    char id_sessao[256];        // chave do dict
    bool is_completed;          // Nega novos pedidos p/ arquivos completos
    uint64_t owner_id;          // Identificador do cliente dono
    info_sessions_t *session;   // Ponteiro para a sessão ativa
} dict_entry_t;

dict_entry_t dict_filesCompleted[MAX_SESSIONS];
int dict_size = 0;

// MÉTODOS DICT
// Busca o índice da chave no dicionário (-1 se não encontrar)
int dict_find(const char *id_sessao) {
    for (int i = 0; i < dict_size; i++) {
        if (strcmp(dict_filesCompleted[i].id_sessao, id_sessao) == 0) {
            return i;
        }
    }
    return -1;
}

// Insere uma nova chave no dicionário e retorna seu índice
int dict_insert(const char *id_sessao) {
    if (dict_size >= MAX_SESSIONS) return -1; // Dicionário cheio

    snprintf(dict_filesCompleted[dict_size].id_sessao, sizeof(dict_filesCompleted[0].id_sessao), "%s", id_sessao);
    dict_filesCompleted[dict_size].is_completed = false;
    dict_filesCompleted[dict_size].owner_id = 0;
    dict_filesCompleted[dict_size].session = NULL;
    
    int index = dict_size;
    dict_size++;
    return index;
}

// Definindo para compilador não gritar
void* work_thread(void *args);
bool is_this_new_package(info_sessions_t *info);

int main(int argc, char *argv[]) {
    int porta = PORT;                          // padrão (9000)
    const char *dir = "./uploads";             // padrão nova pasta dentro do diretório atual do código fonte

    if (argc > 3) {
        fprintf(stderr, "Formato: %s [porta] [diretorio]\n", argv[0]);
        return 1;
    }
    if (argc >= 2) {
        const char *s = argv[1];
        char *fim;
        long p = strtol(s, &fim, 10);
        if (*s == '\0' || *fim != '\0' || p < 1 || p > 65535) {
            fprintf(stderr, "Porta inválida: %s\n", argv[1]);
            return 1;
        }
        porta = (int)p;
    }
    if (argc == 3) {
        dir = argv[2];
    }
    size_t n = strlen(dir);

    // Se já terminar com / está pronto, else adicionar a barra no final
    if (n > 0 && dir[n - 1] == '/') {
        snprintf(dir_path, sizeof(dir_path), "%s", dir);
    } else {
        snprintf(dir_path, sizeof(dir_path), "%s/", dir);
    }

    if (mkdir(dir_path, 0755) < 0 && errno != EEXIST) {
        perror("Erro ao criar diretório");
        return 1;
    }

    struct sockaddr_in server_address, origem_addr;
    socklen_t origem_len = sizeof(origem_addr);
    pacote_dados_t pacote_recebido;

    // Cria socket UDP
    server_sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (server_sockfd < 0) {
        perror("Erro ao criar socket");
        exit(EXIT_FAILURE);
    }

    // Adicionado para evitar erro "Address already in use"
    int reuse = 1;
    setsockopt(server_sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = INADDR_ANY;
    server_address.sin_port = htons(porta);

    // Faz bind do socket na porta definida
    if (bind(server_sockfd, (struct sockaddr *)&server_address, sizeof(server_address)) < 0) {
        perror("Erro no bind");
        close(server_sockfd);
        exit(EXIT_FAILURE);
    }

    printf("[SERVER] Aguardando na porta %d , salvando em %s\n", porta, dir_path);

    while (1) {
        // Recebe pacotes do cliente
        ssize_t bytes_recv = recvfrom(server_sockfd, &pacote_recebido, sizeof(pacote_dados_t), 0,(struct sockaddr *)&origem_addr, &origem_len);
        
        if (bytes_recv < 0) {
            continue;
        }

        char temp_filename[256];
        snprintf(temp_filename, sizeof(temp_filename), "%s", pacote_recebido.file_name);
        char *id_sessao = basename(temp_filename);

        pthread_mutex_lock(&mutex_dict_filesCompleted);

        int index = dict_find(id_sessao);

        if (index == -1) { // Sessão não existe

            // Checa se arquivo final já existe no destino para não sobrescrever
            char final_path[1024];
            snprintf(final_path, sizeof(final_path), "%s%s", dir_path, id_sessao);
            
            if (access(final_path, F_OK) == 0) {
                pthread_mutex_unlock(&mutex_dict_filesCompleted);

                resposta_t resp_erro = { .tipo = MSG_ERRO };
                sendto(server_sockfd, &resp_erro, sizeof(resp_erro), 0, (struct sockaddr *)&origem_addr, origem_len);
                
                printf("[SERVER] Arquivo '%s' já existe em %s. Rejeitando upload.\n", id_sessao, dir_path);
                continue;
            }

            // Tenta criar arquivo .part
            char part_path[1024];
            snprintf(part_path, sizeof(part_path), "%s%s.part", dir_path, id_sessao);
            
            int fd = open(part_path, O_WRONLY | O_CREAT, 0644); // 0644 = permissões OWNER/GROUP/OTHERS: rw-r--r--
            if (fd < 0) {
                perror("[SERVER] open");
                pthread_mutex_unlock(&mutex_dict_filesCompleted);
                continue;
            }

            index = dict_insert(id_sessao);

            if (index == -1) {
                printf("[SERVER] Erro: limite de sessões atingido.\n");
                close(fd);
                pthread_mutex_unlock(&mutex_dict_filesCompleted);
                continue;
            }

            dict_filesCompleted[index].owner_id = pacote_recebido.client_id;

            // Cria a struct de sessão
            info_sessions_t *new_session = (info_sessions_t *)malloc(sizeof(info_sessions_t));
            
            snprintf(new_session->id_sessao, sizeof(new_session->id_sessao), "%s", id_sessao);
            new_session->owner_id = pacote_recebido.client_id;
            new_session->fd = fd;
            new_session->offset = 0;
            new_session->next_seq_esperado = 0;
            new_session->pacote_pendente = false;

            pthread_mutex_init(&new_session->mutex_pacote, NULL);
            pthread_cond_init(&new_session->condition, NULL);

            dict_filesCompleted[index].session = new_session;

            // Cria a work_thread
            int result = pthread_create(&new_session->thread, NULL, work_thread, (void *)new_session);
            if (result != 0) {
                fprintf(stderr, "Error creating thread: %s (Error code: %d)\n", strerror(result), result);
                pthread_mutex_unlock(&mutex_dict_filesCompleted);
                return 1;
            }

        } else if (dict_filesCompleted[index].owner_id != pacote_recebido.client_id) {

            // Arquivo já existe mas não é o dono: rejeitar
            pthread_mutex_unlock(&mutex_dict_filesCompleted);

            resposta_t resp_erro = { .tipo = MSG_ERRO };

            sendto(server_sockfd, &resp_erro, sizeof(resp_erro), 0, (struct sockaddr *)&origem_addr, origem_len);
            printf("[SERVER] Arquivo '%s' pertence a outro cliente. Rejeitando pacote.\n", id_sessao);
            continue;

        } else if (dict_filesCompleted[index].is_completed == true) {

            // É o dono, mas o arquivo já foi concluído (retransmissão por perda do ACK_FINAL)
            pthread_mutex_unlock(&mutex_dict_filesCompleted);

            resposta_t resp_ack_final = {
                .tipo = MSG_ACK_FINAL,
                .seq = pacote_recebido.seq,
                .offset = 0
            };

            sendto(server_sockfd, &resp_ack_final, sizeof(resp_ack_final), 0, (struct sockaddr *)&origem_addr, origem_len);
            printf("[SERVER] Arquivo '%s' já concluído. Reenviando ACK_FINAL para o dono.\n", id_sessao);
            continue;
        }

        // Se chegou aqui: sessão ativa e válida do mesmo dono (ou criada agora)
        info_sessions_t *session = dict_filesCompleted[index].session;
        if (!session) {
            pthread_mutex_unlock(&mutex_dict_filesCompleted);
            continue;
        }

        pthread_mutex_lock(&session->mutex_pacote);
        pthread_mutex_unlock(&mutex_dict_filesCompleted);

        session->pacote_atual = pacote_recebido;
        session->cliente_addr = origem_addr;
        session->cliente_len = origem_len;
        session->pacote_pendente = true;

        pthread_mutex_unlock(&session->mutex_pacote);
        pthread_cond_signal(&session->condition);
    }

    close(server_sockfd);
    return 0;
}


void* work_thread(void *args) {
    info_sessions_t *info = (info_sessions_t *)args;
    bool isFinished = false;

    while (!isFinished) {
        pthread_mutex_lock(&info->mutex_pacote);

        while (!info->pacote_pendente) {
            pthread_cond_wait(&info->condition, &info->mutex_pacote);
        }

        // Só acorda quando dispatcher dá signal (condition worker thread id_sessao)
        // Quando acordado pega automaticamente o mutex
        info->pacote_pendente = false;
        isFinished = is_this_new_package(info);

        // Solta somente após ter feito cálculos e enviado o ACK
        pthread_mutex_unlock(&info->mutex_pacote);
    }

    // Finalizou o arquivo. isFinished = True
    pthread_mutex_lock(&mutex_dict_filesCompleted);

    int index = dict_find(info->id_sessao);
    if (index != -1) {
        dict_filesCompleted[index].is_completed = true;
        dict_filesCompleted[index].session = NULL;
    }

    pthread_mutex_unlock(&mutex_dict_filesCompleted);

    pthread_mutex_destroy(&info->mutex_pacote);
    pthread_cond_destroy(&info->condition);

    // Liberando memória
    free(info);
    pthread_detach( pthread_self() ); // Como thread dispatcher não vai dar join nunca, detach garante liberação recursos assim que exit
    pthread_exit(NULL);
}

bool is_this_new_package(info_sessions_t *info) {
    uint32_t seq_recebido = info->pacote_atual.seq;
    uint32_t seq_esperado = info->next_seq_esperado;

    if (seq_esperado == seq_recebido) {
        // Pacote novo / esperado: grava bloco no arquivo
        // Servidor/ worker thread: implementa salvamento arquivo por partes (.part)

        ssize_t written = pwrite(info->fd, info->pacote_atual.data, info->pacote_atual.length, info->offset);
        
        if (written != (ssize_t)info->pacote_atual.length) { //não escreveu o que eu esperava que escrevesse (pacote.length)
            perror("pwrite");
            // não avança offset/seq nem manda ACK — falha de escrita, cliente vai mandar pacote novamente
            return false;
        }

        info->offset += info->pacote_atual.length;
        info->next_seq_esperado++;

        // Checa se é o último pacote do arquivo
        if (info->pacote_atual.tipo == MSG_DATA_FINAL) {
            fsync(info->fd);
            close(info->fd);

            char part_path[1024], final_path[1024];
            snprintf(part_path, sizeof(part_path), "%s%s.part", dir_path, info->id_sessao);
            snprintf(final_path, sizeof(final_path), "%s%s", dir_path, info->id_sessao);
            rename(part_path, final_path); //renomeando .part para nome original (salvo em id_sessao)

            resposta_t resposta;
            resposta.tipo = MSG_ACK_FINAL;
            resposta.seq = info->next_seq_esperado;
            resposta.offset = info->offset;

            sendto(server_sockfd, &resposta, sizeof(resposta), 0,(struct sockaddr *)&info->cliente_addr, info->cliente_len);

            printf("[WORKER %s] Arquivo concluido com sucesso!\n", info->id_sessao);
            return true; // Mata a thread
        }

        // Envia ACK intermed e pede next package
        resposta_t resposta;
        resposta.tipo = MSG_ACK;
        resposta.seq = info->next_seq_esperado;
        resposta.offset = info->offset;

        sendto(server_sockfd, &resposta, sizeof(resposta), 0,(struct sockaddr *)&info->cliente_addr, info->cliente_len);

        return false;
    } else {
        // Pacote fora de ordem ou duplicado: manda o seq esperado
        resposta_t resposta;
        resposta.tipo = MSG_ACK;
        resposta.seq = seq_esperado;
        resposta.offset = info->offset;

        sendto(server_sockfd, &resposta, sizeof(resposta), 0,(struct sockaddr *)&info->cliente_addr, info->cliente_len);

        return false;
    }
}