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
#include "include/protocol.h"


int criar_socket(const char *ip_servidor, struct sockaddr_in *serv){
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if(sock < 0){
        perror("socket");
        return -1;
    }

    serv->sin_family = AF_INET;
    serv->sin_port = htons(PORT);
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
    if (argc < 3){
        printf("./cliente <ip_servidor> <caminho_arquivo>");
        return 1;
    }
    
    const char * ip_servidor = argv[1];
    const char * caminho_arquivo = argv[2]; 
    int sock = criar_socket(ip_servidor, &serv);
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
   
    printf("nome=%s tamanho=%ld\n", nome, tamanho);

    /*
     pacote_dados_t pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.tipo = MSG_DATA_FINAL;
    pkt.seq = 0;
    pkt.length = 0;
    const char * teste = "teste";
    strncpy(pkt.file_name, teste, sizeof(pkt.file_name) -1);
    if(sendto(sock, &pkt, sizeof(pkt), 0, (struct sockaddr *)&serv, sizeof(serv)) < 0){
        printf("erro ao enviar teste");
        return -1;
    }

    resposta_t resp;
    recvfrom(sock, &resp, sizeof(resp), 0, NULL, NULL);

    printf("%u", resp.tipo);
    printf("%u", resp.seq);
    printf("%u", resp.offset);
    */
}

//leitura de arquivo
//stop and wait
