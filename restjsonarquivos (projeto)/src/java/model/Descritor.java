/*
 * Click nbfs://nbhost/SystemFileSystem/Templates/Licenses/license-default.txt to change this license
 * Click nbfs://nbhost/SystemFileSystem/Templates/Classes/Class.java to edit this template
 */
package model;

import java.math.BigDecimal;

public class Descritor {
    private String nome;
    private BigDecimal tamanho;
    private boolean emTransferencia, diretorio;

    public BigDecimal getTamanho() {
        return tamanho;
    }

    public String getNome() {
        return nome;
    }

    public boolean isEmTransferencia() {
        return emTransferencia;
    }

    public boolean isDiretorio() {
        return diretorio;
    }
    
    

    public void setTamanho(BigDecimal tamanho) {
        this.tamanho = tamanho;
    }

    public Descritor(String nome, BigDecimal tamanho, boolean emTransferencia, boolean diretorio) {
        this.nome = nome;
        this.tamanho = tamanho;
        this.emTransferencia = emTransferencia;
        this.diretorio = diretorio;
    }

    @Override
    public String toString() {
        return "Descritor{" +
                "nome='" + nome +
                ", tamanho=" + tamanho +
                ", emTransferencia=" + emTransferencia +
                ", diretorio=" + diretorio +
                '}';
    }
}
