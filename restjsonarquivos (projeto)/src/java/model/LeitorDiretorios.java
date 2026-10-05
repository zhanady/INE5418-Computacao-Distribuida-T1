package model;


import java.io.IOException;
import java.math.BigDecimal;
import java.nio.file.*;
import java.nio.file.attribute.BasicFileAttributes;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Deque;
import java.util.List;

public class LeitorDiretorios {
    public List<Descritor> lerArquivos(Path path) {
        if (!path.toFile().isDirectory()) {
            BigDecimal tamanho = new BigDecimal(path.toFile().length());
            String nomeArquivo = path.normalize().toString();
            Descritor arquivo;
            if (nomeArquivo.endsWith(".part"))
                arquivo = new Descritor(nomeArquivo.substring(0, nomeArquivo.length() - 5),
                    tamanho, true, false);
            else
                arquivo = new Descritor(nomeArquivo, tamanho, false, false);
            return new ArrayList<>(List.of(arquivo));
        }
        
        
        List<Descritor> arquivosVerificados = new ArrayList<>();
        Leitor l = new Leitor(arquivosVerificados);
        try {
            Files.walkFileTree(path, l);
        } catch (IOException ex) {
            throw new RuntimeException(ex);
        }
        return arquivosVerificados;
    }
}

class Leitor implements FileVisitor<Path> {
    private Deque<Descritor> diretorios;
    private Descritor diretorioAtual;
    private List<Descritor> arquivosVerificados;
    private Path diretorioRaiz;


    public Leitor(List<Descritor> list) {
        diretorios = new ArrayDeque<>();
        arquivosVerificados = list;
    }

    @Override
    public FileVisitResult preVisitDirectory(Path dir, BasicFileAttributes attrs) throws IOException {
        Descritor diretorio;
        if (diretorios.isEmpty()) {
            diretorio = new Descritor(".", BigDecimal.ZERO, false, true);
            diretorioRaiz = dir;
        } else
            diretorio = new Descritor(diretorioRaiz.relativize(dir).normalize().toString(), BigDecimal.ZERO, false, true);
        diretorios.push(diretorio);
        diretorioAtual = diretorio;
        return FileVisitResult.CONTINUE;
    }

    @Override
    public FileVisitResult visitFile(Path file, BasicFileAttributes attrs) throws IOException {
        BigDecimal tamanho = new BigDecimal(file.toFile().length());
        String nomeArquivo = diretorioRaiz.relativize(file).normalize().toString();
        Descritor arquivo;
        if (nomeArquivo.endsWith(".part"))
            arquivo = new Descritor(nomeArquivo.substring(0, nomeArquivo.length() - 5),
                tamanho, true, false);
        else
            arquivo = new Descritor(nomeArquivo, tamanho, false, false);
        arquivosVerificados.add(arquivo);
        diretorioAtual.setTamanho(diretorioAtual.getTamanho().add(tamanho));
        return FileVisitResult.CONTINUE;
    }

    @Override
    public FileVisitResult visitFileFailed(Path file, IOException exc) throws IOException {
        exc.printStackTrace();
        return visitFile(file, null);
    }

    @Override
    public FileVisitResult postVisitDirectory(Path dir, IOException exc) throws IOException {
        Descritor diretorio = diretorios.pop();
        if (!diretorios.isEmpty()) {
            Descritor diretorioPai = diretorios.pop();
            BigDecimal tamanho = diretorioPai.getTamanho();
            diretorioPai.setTamanho(tamanho.add(diretorio.getTamanho()));
            diretorios.push(diretorioPai);
            diretorioAtual = diretorioPai;
        }
        arquivosVerificados.add(0, diretorio);
        return FileVisitResult.CONTINUE;
    }
}


