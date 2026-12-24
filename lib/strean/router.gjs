golem router

import .response

muts routes = {}
muts route_formats = {}

pub fn add(method: string, path: string, handler, format: string) {
    lt key = method + " " + path
    routes[key] = handler
    route_formats[key] = format
}

pub fn get(path: string, handler) { add("GET", path, handler, "text") }
pub fn post(path: string, handler) { add("POST", path, handler, "text") }
pub fn put(path: string, handler) { add("PUT", path, handler, "text") }
pub fn patch(path: string, handler) { add("PATCH", path, handler, "text") }
pub fn delete(path: string, handler) { add("DELETE", path, handler, "text") }
pub fn options(path: string, handler) { add("OPTIONS", path, handler, "text") }
pub fn post_as(path: string, handler, format: string) { add("POST", path, handler, format) }
pub fn get_as(path: string, handler, format: string) { add("GET", path, handler, format) }
pub fn put_as(path: string, handler, format: string) { add("PUT", path, handler, format) }
pub fn patch_as(path: string, handler, format: string) { add("PATCH", path, handler, format) }
pub fn delete_as(path: string, handler, format: string) { add("DELETE", path, handler, format) }

fn path_match(pattern: string, path: string): bool {
    lt expected = pattern.split("/")
    lt actual = path.split("/")
    lt expected_count = expected.len()
    lt actual_count = actual.len()
    muts index = 0
    if expected_count != actual_count {
        ret false
    }
    for route_part in expected {
        lt value = actual[index]
        lt wildcard = route_part.contains(":")
        if wildcard {
            index = index + 1
        }
        if !wildcard {
            if route_part != value {
                ret false
            }
        }
        if !wildcard {
            index = index + 1
        }
    }
    ret true
}

fn set_params(pattern: string, path: string, request: any) {
    lt expected = pattern.split("/")
    lt actual = path.split("/")
    lt params = request["params"]
    muts index = 0
    for route_part in expected {
        lt value = actual[index]
        lt wildcard = route_part.contains(":")
        lt parameter_parts = route_part.split_once(":")
        if wildcard {
            params[parameter_parts[1]] = value
            index = index + 1
        }
        if !wildcard {
            index = index + 1
        }
    }
    request["params"] = params
}

pub fn dispatch(request: any): any {
    lt method = request["method"]
    lt path = request["path"]
    muts path_exists = false

    if type_of(method) != "string" || type_of(path) != "string" {
        ret response::status(400, "Router Error: malformed request; expected a string HTTP method and path.")
    }

    for key in routes {
        if type_of(key) != "string" {
            ret response::status(500, "Router Error: registered route key is not a string; routing cannot continue safely.")
        }
        lt route_parts = key.split(" ")
        if route_parts.len() < 2 {
            ret response::status(500, "Router Error: malformed route key '" + key + "'. Expected '<METHOD> <PATH>'.")
        }
        lt matched = path_match(route_parts[1], path)
        if matched == true {
            if route_parts[0] == method {
                request["params"] = {}
                set_params(route_parts[1], path, request)
                lt handler = routes[key]
                lt format = route_formats[key]
                if type_of(handler) == "string" {
                    if format == "json" { ret response::json(handler) }
                    if format == "stream" { ret response::stream(handler) }
                    if format == "text" { ret response::text(handler) }
                    ret response::html(handler)
                }
                lt result = handler(request)
                if result["__strean_response"] == true {
                    ret result
                }
                if format == "html" { ret response::html(result) }
                if format == "json" { ret response::json(result) }
                if format == "stream" { ret response::stream(result) }
                ret response::text(result)
            }
            path_exists = true
        }
    }

    if path_exists {
        ret response::status(405, "Method Not Allowed: method '" + method + "' is not registered for path '" + path + "'.")
    }
    ret response::status(404, "Route Not Found: no route matches path '" + path + "'.")
}
