import native_test as native

let result = native::add(19, 23)
if result == 42 {
    print("OK native C module imported and called")
} else {
    print("FAIL native C module returned " + str(result))
}

if native::greeting() == "bonjour depuis C" {
    print("OK native C string return")
} else {
    print("FAIL native C string return")
}

let token = native::create_token()
if native::read_token(token) == 42 {
    print("OK native C pointer round trip")
} else {
    print("FAIL native C pointer round trip")
}

let even = native::is_even(42)
if even == true {
    print("OK native C boolean return")
} else {
    print("FAIL native C boolean return")
}

let callback_hits = 0
fn record_native_callback() {
    callback_hits = callback_hits + 1
}
native::trigger_callback(record_native_callback)
if callback_hits == 1 {
    print("OK native C callback into Goscript")
} else {
    print("FAIL native C callback into Goscript")
}
