#ifndef PROTOCOL_H
#define PROTOCOL_H

// Definições compartilhadas entre cliente e servidor

#include <stdint.h>

#define PORT 9000         // Porta padrão p/ clientes acessarem, pode ser alterada
#define PACKET_SIZE 32768 // 32 KB

typedef enum {
    MSG_DATA = 1,       // cliente -> servidor: bloco de dados intermediário
    MSG_DATA_FINAL = 2, // cliente -> servidor: último bloco de dados

    MSG_ACK = 3,        // servidor -> cliente: confirmação e pede próximo
    MSG_ACK_FINAL = 4,  // servidor -> cliente: confirmação de fim de arquivo
    MSG_ERRO = 5        // servidor -> cliente: erro
} tipo_msg_t;

// Estrutura do Pacote de Dados (cliente -> servidor)
typedef struct {
    uint32_t tipo;
    char file_name[256];
    uint32_t seq;
    uint32_t length;
    uint64_t client_id;
    char data[PACKET_SIZE];
} pacote_dados_t;

// Estrutura da Resposta (servidor -> cliente)
typedef struct {
    uint32_t tipo;
    uint32_t seq;       // Alg STOP-WAIT
    uint32_t offset;    // posicao em bytes
} resposta_t;

#endif // PROTOCOL_H
