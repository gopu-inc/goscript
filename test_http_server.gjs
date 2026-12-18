// Run with ./gd test_http_server.gjs, then request it with:
// curl -i http://127.0.0.1:8080/

fn main() {
    // on teste l'api de ollama en loocal
    lt res = gs_http_get("http://127.0.0.1:11434/v1/tags")
    println(res)
}