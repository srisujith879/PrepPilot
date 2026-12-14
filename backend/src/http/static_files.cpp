// Serves the built React app, so the whole product runs as one process on one port.
#include <filesystem>
#include <fstream>
#include <sstream>

#include "http/routes.hpp"

namespace pp::http {
namespace fs = std::filesystem;
namespace {

std::string mimeType(const fs::path& path) {
  const std::string ext = path.extension().string();
  if (ext == ".html") return "text/html; charset=utf-8";
  if (ext == ".js") return "text/javascript; charset=utf-8";
  if (ext == ".css") return "text/css; charset=utf-8";
  if (ext == ".json") return "application/json";
  if (ext == ".svg") return "image/svg+xml";
  if (ext == ".png") return "image/png";
  if (ext == ".woff2") return "font/woff2";
  if (ext == ".yaml") return "application/yaml; charset=utf-8";
  return "application/octet-stream";
}

crow::response fileResponse(const fs::path& path, const std::string& cache) {
  std::ifstream input(path, std::ios::binary);
  if (!input) return errorReply(404, "not_found", "Not found.");
  std::stringstream content;
  content << input.rdbuf();
  crow::response res(200, content.str());
  res.set_header("Content-Type", mimeType(path));
  res.set_header("Cache-Control", cache);
  return res;
}

}  // namespace

void registerStaticFiles(App& app, const std::string& webDir, const std::string& openApiFile) {
  CROW_ROUTE(app, "/api/openapi.yaml")([openApiFile] { return fileResponse(openApiFile, "no-cache"); });

  // Note: never call res.end() here. Crow ends catch-all responses itself, and ending
  // twice corrupts the next request on the same keep-alive connection.
  CROW_CATCHALL_ROUTE(app)([webDir](const crow::request& req, crow::response& res) {
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(webDir, ec);
    const bool isApi = req.url.rfind("/api/", 0) == 0;
    if (ec || isApi || req.method != crow::HTTPMethod::Get || !fs::exists(root / "index.html")) {
      res = errorReply(404, "not_found", "Not found.");
      return;
    }
    const fs::path target = fs::weakly_canonical(root / fs::path(req.url).relative_path(), ec);
    // Path traversal protection: the resolved file must still be inside the web folder.
    const auto relative = target.lexically_relative(root);
    const bool inside = !relative.empty() && *relative.begin() != "..";
    if (!ec && inside && fs::is_regular_file(target)) {
      const bool hashed = relative.begin()->string() == "assets";  // Vite puts a content hash in the name
      res = fileResponse(target, hashed ? "public, max-age=31536000, immutable" : "no-cache");
    } else if (fs::path(req.url).extension().empty()) {
      res = fileResponse(root / "index.html", "no-cache");  // client-side routes
    } else {
      res = errorReply(404, "not_found", "Not found.");
    }
  });
}

}  // namespace pp::http
