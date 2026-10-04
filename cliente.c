#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/time.h>
#include <errno.h>
#include <libgen.h>
#include <sys/random.h>
#include "include/protocol.h"
#define MAX_TENTATIVAS 15

uint64_t carregar_ou_criar_id(const char *caminho) {
    char path_id[600];
    snprintf(path_id, sizeof(path_id), "%s.id", caminho);

    uint64_t id = 0;

    // Tenta ler o ID existente
    FILE *f = fopen(path_id, "rb");
    if (f) {
        fread(&id, sizeof(id), 1, f);
        fclose(f);
        if (id != 0){
            return id;   
        }
    }

    // Cria novo se não existir
    getrandom(&id, sizeof(id), 0);

    // Salva no diretório atual  para persistir
    f = fopen(path_id, "wb");
    if (f) {
        fwrite(&id, sizeof(id), 1, f);
        fclose(f);
    }

    return id;
}

void remover_arquivo_id(const char *caminho) {
    char path_id[600];
    snprintf(path_id, sizeof(path_id), "%s.id", caminho);
    unlink(path_id);
}

void montar_pacote(pacote_dados_t *pkt, FILE *arquivo, const char *nome, uint32_t seq, uint32_t offset, long tamanho, uint64_t client_id){
    memset(pkt, 0, sizeof(*pkt));
    fseek(arquivo, offset, SEEK_SET);
    size_t n = fread(pkt->data, 1, PACKET_SIZE, arquivo);
    pkt->length = n;
    pkt->seq = seq;
    pkt->client_id = client_id;
    strncpy(pkt->file_name, nome, sizeof(pkt->file_name)-1);
    if((long)offset + (long)n >= tamanho){
        pkt->tipo = MSG_DATA_FINAL;
    }
    else{
        pkt->tipo = MSG_DATA;
    }
}

int enviar_e_esperar(int sock, struct sockaddr_in *serv, pacote_dados_t *pkt, resposta_t *resp){
    for(int tentativa = 1; tentativa <= MAX_TENTATIVAS; tentativa++){
        if (sendto(sock, pkt, sizeof(*pkt), 0, (struct sockaddr *)serv, sizeof(*serv)) < 0) {
            perror("sendto");
            return -1;
        }

        // espera a resposta; o SO_RCVTIMEO (500 ms) faz o recvfrom
        // desistir e retornar -1 se nada chegar a tempo
        ssize_t r;
        while ((r = recvfrom(sock, resp, sizeof(*resp), 0, NULL, NULL)) >= 0) {
            if (resp->tipo == MSG_ACK && resp->seq <= pkt->seq) {
                continue;
            }
            return 0; 
        }

        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            printf("[timeout] retransmitindo seq=%u (tentativa %d)\n", pkt->seq, tentativa);
            continue;
        }
        perror("recvfrom");
        return -1;
    }

    return -1;
}

int stop_and_wait(int sock, struct sockaddr_in *serv, FILE *arquivo, long tamanho, const char *nome, const char *caminho, uint64_t client_id){
    uint32_t seq = 0;
    uint32_t offset = 0;
    pacote_dados_t pkt;
    resposta_t rsp;
    bool primeira_resposta = true;
    int proximo_marco = 25;
    while(true){
        montar_pacote(&pkt, arquivo, nome, seq, offset, tamanho, client_id);

        int retorno = enviar_e_esperar(sock, serv, &pkt, &rsp);
        if(retorno < 0){
            fprintf(stderr, "Servidor não responde, desistindo\n");
            return -1;
        }

        switch(rsp.tipo){
            case MSG_ACK_FINAL:
                remover_arquivo_id(caminho);
                printf("Transferência concluída (%ld bytes)\n", tamanho);
                return 0;

            case MSG_ERRO:
                remover_arquivo_id(caminho);
                fprintf(stderr, "Aviso: já existe um arquivo com o nome '%s' no servidor ou pertence a outro cliente. Envio cancelado.\n", nome);
                return -1;

            case MSG_ACK:
                if(primeira_resposta){
                    //retomada 
                    seq = rsp.seq;
                    offset = rsp.offset;
                    primeira_resposta = false;
                    if(seq != pkt.seq + 1){ //servidor pulou além do pacote 0
                        printf("Retomando a partir do byte %u\n", offset);
                    }
                    //pula os marcos que já ficaram para trás na retomada
                    while(proximo_marco < 100 && (long)offset * 100 / tamanho >= proximo_marco){
                        proximo_marco += 25;
                    }
                }
                else if(rsp.seq == seq + 1){
                    //pacote confirmado, avancar
                    seq = rsp.seq;
                    offset = rsp.offset;
                    if(proximo_marco < 100 && (long)offset * 100 / tamanho >= proximo_marco){
                        printf("Progresso: %d%%\n", proximo_marco);
                        proximo_marco += 25;
                    }
                }
                break;

            default:
                fprintf(stderr, "Resposta desconhecida do servidor (tipo=%u)\n", rsp.tipo);
                return -1;
        }
    }
}

int criar_socket(const char *ip_servidor, int porta, struct sockaddr_in *serv){
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if(sock < 0){
        perror("socket");
        return -1;
    }

    serv->sin_family = AF_INET;
    serv->sin_port = htons(porta);
    if (inet_pton(AF_INET, ip_servidor, &serv->sin_addr) != 1) {
        fprintf(stderr, "IP inválido: %s\n", ip_servidor);
        close(sock);
        return -1;
    }
    struct timeval timeval = { .tv_sec = 0, .tv_usec = 500000};
    if(setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeval, sizeof(timeval)) < 0 ){
        perror("Erro ao setar timeout");
        close(sock);
        return -1;
    }
    return sock;
}


FILE *abrir_arquivo(const char * caminho, long *tamanho, char *nome, size_t nome_len){
    FILE *arquivo;

    if((arquivo = fopen(caminho, "rb")) == NULL){
        perror(caminho);
        return NULL;
    }

    fseek(arquivo, 0, SEEK_END); //descobrir tamanho
    *tamanho = ftell(arquivo);
    if (*tamanho < 0) { perror("ftell"); fclose(arquivo); return NULL; }
    fseek(arquivo, 0, SEEK_SET);

    char copia [512];
    strncpy(copia, caminho, sizeof(copia)-1);
    copia[sizeof(copia)-1] = '\0';

    char *base = basename(copia);

    strncpy(nome, base, nome_len -1);
    nome[nome_len -1] = '\0';

    return arquivo;
}

int main(int argc, char *argv[]){
    struct sockaddr_in serv = {0};
    int porta = PORT; // 9000 por padrão
    if (argc == 4) {
        porta = atoi(argv[3]); // se o usuário passou alguma porta, usar ela (obrigatório dar match com porta do servidor)
    } else if (argc != 3) {
        printf("Formato: %s <ip_servidor> <caminho_arquivo> [porta]\n", argv[0]);
        return 1;
    }
    
    const char * ip_servidor = argv[1];
    const char * caminho_arquivo = argv[2]; 

    printf("Enviando na porta %d, certifique-se de ser igual à do servidor\n", porta);

    int sock = criar_socket(ip_servidor, porta, &serv);
    if(sock < 0){
        return 1;
    }
    
    long tamanho;
    char nome[256];
    FILE * arquivo = abrir_arquivo(caminho_arquivo, &tamanho, nome, sizeof(nome));
    if (arquivo == NULL) {
        close(sock);
        return 1;
    }
   
    uint64_t client_id = carregar_ou_criar_id(caminho_arquivo);
    printf("nome=%s tamanho=%ld client_id=%lu\n", nome, tamanho, (unsigned long)client_id);

    int r = stop_and_wait(sock, &serv, arquivo, tamanho, nome, caminho_arquivo, client_id);
    fclose(arquivo);
    close(sock);
    return r == 0 ? 0 : 1;
}
