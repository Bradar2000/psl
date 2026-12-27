# PSL - Pratical Scripting Language

**PSL** is a C++20 scripting language runtime focused on small programs, automation, web applications, and HTML.

> **Release status: 1.0.0-alpha.** The built-in HTTP/1.1 server should NOT be used in production, only for local testing and development. Read [the server limitations](docs/HTTP_SERVER.md) before exposing it to a network.

## Build

Requirements:

- CMake 3.20 or newer
- C++20 compiler (GCC 10+, Clang 12+, or a recent MSVC toolset is a reasonable starting point)
- POSIX sockets on Unix-like systems; Winsock on Windows

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build --output-on-failure
```

Install the CLI and C++ library:

```sh
cmake --install build --prefix /usr/local
```

The CMake package exports `PSL::psl_core` for applications that want to embed the interpreter. Example:
```cmake
find_package(PSL CONFIG REQUIRED)
target_link_libraries(my_application PRIVATE PSL::psl_core)
```

Create a source distribution archive with CPack:
```sh
cd build
cpack -G TGZ
# or: cpack -G ZIP
```

## Run and validate syntax on scripts
```sh
psl examples/hellp.psl
psl --check examples/web/router.psl
```

Arguments after the script path are available as `args` and `argv` arrays, with `argc` as their count. `script` contains the absolute script path.

## Language example:
```psl
const product = "PSL"
let numbers = [2, 3, 5, 7]

fn total(values) {
    let result = 0

    for value in values {
        result += value
    }

    return result
}

try {
    println(product + " total: " + total(numbers))
    println(product + " total 2: " + total("")) /* gives an error since its not an array */
} catch (error) {
    println("Failure: " + error.message)
}
```

PSL also supports strings, numbers, booleans, `null`, arrays, objects, assignment operators, arithmetric and comparison operators, logical short-circuit operators, ternary expressions, `if`/`else`, `while`, `for ... in`, functions, returns, `break`, `continue`, `try`/`catch`, requires, and JSON operations.

## HTML templates

A source file containing `<%psl` is treated as a mixed template. Text outside code blocks is emitted unchanged; code inside the delimiters is executed. A `.psl` file without template delimiters is executed as a normal script.

```html
<!doctype html>
<html>
<body>
    <%psl
        const page_title = "Welcome"
        const names = ["Ada","Grace","Linus","Maya's Dog","That's cool!"]
    %>
    <h1><%psl print(html_escape(page_title)) %></h1>
    <ul>
        <%psl
            for name in names {
                print("<li>" + html_escape(name) + "</li>")
            }
        %>
    </ul>
</body>
</html>
```

Use `html_escape(<string>)` to escape a string for HTML, without needing to worry about XSS.

## Request and response API

Inside a server script, `request` is an object containing:

- `request.method`: HTTP method (GET, POST, PUT, DELETE, PATCH, ...)
- `request.path`: Decoded path without the query string
- `request.target`: Original request target
- `request.body`: Request body as a string
- `request.client_ip`: Numeric Peer Address
- `request.headers`: Lower-case header-name object
- `request.query` / `request.params`: query-string object
- `request.form`: URL-encoded form fields when applicable

`response` is mutable:
```psl
response.status = 201
response.headers["Content-Type"] = "application/json; charset=utf-8"
response.body = json_encode({success: true})
```

Convenience functions:
```psl
/* Header related */
set_status(404)
set_header("Cache-Control", "no-store")

/* Responses */
json({ok: true, count: 3})
redirect("/login", 302)

abort(403, "Forbidden")
```

If `response.body` is not set, text emitted with `print`, `write`, or `println` becomes the response body. `json(value)` serializes the value and sets the JSON content type.

## Standard built-ins

The initial standard library includes:

- Output/conversion: `print`, `write`, `println`
- Collections: `len`, `range`, `contains`, `join`, `split`
- JSON: `json_encode`, `json_decode`
- Environment/time: `env`, `clock_ms`, `sleep_ms`
- Files: `file_read_contents`, `file_write_contents`, `is_file`, `is_folder`, `folder_exists`, `file_exists`, `require`
- Checks: `assert`, `throw`

Standard modules:

```psl
require "std/json" as json
require "std/math" as math

const payload = json.encode({answer: 42})
println(math.sqrt(81))
```

File imports can be written as `ìmport "./module.psl" as module`; without the `as`, the imported file executes in the current environment.
