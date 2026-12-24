golem http
pub fn get(url: string): string { ret gs_http_get(url) }

pub fn serve_raw(port: int, handler): int {
    lt server = gs_tcp_server(port)
    if server < 0 {
        ret -1
    }
    while true {
        lt client = gs_tcp_accept(server)
        if client < 0 {
            continue
        }
        lt raw_request = gs_tcp_recv_http(client, 65536)
        if raw_request != "" {
            lt raw_response = handler(raw_request)
            gs_tcp_send(client, raw_response)
        }
        gs_tcp_close(client)
    }
}

pub fn serve_raw_on(host: string, port: int, handler): int {
    lt server = gs_tcp_server_host(host, port)
    if server < 0 {
        ret -1
    }
    while true {
        lt client = gs_tcp_accept(server)
        if client < 0 {
            continue
        }
        lt raw_request = gs_tcp_recv_http(client, 65536)
        if raw_request != "" {
            lt raw_response = handler(raw_request)
            gs_tcp_send(client, raw_response)
        }
        gs_tcp_close(client)
    }
}
