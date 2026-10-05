package controller;


import jakarta.json.bind.Jsonb;
import jakarta.json.bind.JsonbBuilder;
import java.io.IOException;
import jakarta.servlet.ServletException;
import jakarta.servlet.annotation.WebServlet;
import jakarta.servlet.http.HttpServlet;
import jakarta.servlet.http.HttpServletRequest;
import jakarta.servlet.http.HttpServletResponse;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.List;
import model.Descritor;
import model.LeitorDiretorios;

/**
 *
 * @author Cael
 */
@WebServlet(urlPatterns = {"/files"})
public class FilesServlet extends HttpServlet {

    /**
     * Processes requests for both HTTP <code>GET</code> and <code>POST</code>
     * methods.
     *
     * @param request servlet request
     * @param response servlet response
     * @throws ServletException if a servlet-specific error occurs
     * @throws IOException if an I/O error occurs
     */
    protected void processRequest(HttpServletRequest request, HttpServletResponse response)
            throws ServletException, IOException {
        doGet(request, response);
    }

    // <editor-fold defaultstate="collapsed" desc="HttpServlet methods. Click on the + sign on the left to edit the code.">
    /**
     * Handles the HTTP <code>GET</code> method.
     *
     * @param request servlet request
     * @param response servlet response
     * @throws ServletException if a servlet-specific error occurs
     * @throws IOException if an I/O error occurs
     */
    @Override
    protected void doGet(HttpServletRequest request, HttpServletResponse response)
            throws ServletException, IOException {
        LeitorDiretorios leitor = new LeitorDiretorios();
        Path initialPath = Paths.get("../../../../../");
        Path path;
        File file = initialPath.resolve(Paths.get("diretorio.asdfghjkln")).toFile();
        try (FileReader r = new FileReader(file); BufferedReader reader = new BufferedReader(r)) {
            path = initialPath.resolve(Paths.get(reader.readLine()));
        } catch (IOException e) {
            throw new RuntimeException(e);
        }
        
        List<Descritor> arquivos = leitor.lerArquivos(path);
        
        response.setContentType("application/json");
        response.setCharacterEncoding("UTF-8");
        
        try (Jsonb jsonb = JsonbBuilder.create()) {
            String jsonOutput = jsonb.toJson(arquivos).replace("\\\\", "\\");
            
            response.getWriter().print(jsonOutput);
            
        } catch (Exception e) {
            response.sendError(HttpServletResponse.SC_INTERNAL_SERVER_ERROR, e.getMessage());
            throw new RuntimeException(e);
        }
    }

    /**
     * Handles the HTTP <code>POST</code> method.
     *
     * @param request servlet request
     * @param response servlet response
     * @throws ServletException if a servlet-specific error occurs
     * @throws IOException if an I/O error occurs
     */
    @Override
    protected void doPost(HttpServletRequest request, HttpServletResponse response)
            throws ServletException, IOException {
        doGet(request, response);
    }

    /**
     * Returns a short description of the servlet.
     *
     * @return a String containing servlet description
     */
    @Override
    public String getServletInfo() {
        return "Short description";
    }// </editor-fold>

}
