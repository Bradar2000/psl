# PSL built-in HTTP server

The bundled server is a lightweight HTTP/1.x development server. It supports static files, PSL scripts and one-file mode.

## Commands

```sh
# Serve a directory. Defaults to 127.0.0.1:8080 if --bind is omitted
psl --server --bind 127.0.0.1:8080 ./public

# Bind to a LAN interface. That IP must be assigned to the server machine.
psl --server --bind 192.168.0.1:8080 ./public

# Bind IPv6:
psl --server --bind '[::1]:8080' ./public

# All requests execute one PSL source file, independent of its extension.
psl --server --bind 127.0.0.1:8080 ./router.php
```

## Document-root behavior

- `/` and directory requests look for `index.psl`, then `ìndex.html` or `index.htm` if not present.
- `psl` files are executed by the PSL interpreter.
- `.html` and `.htm` files are rendered as templates only when they contain `<%psl`.
- Other files are served as static bytes with a basic MIME-type map.
- Directory listing is disabled.
- Hidden path components are denied, except `.well-known`.
- Resolved paths are checked against the canonical document root to prevent traversal and symlink escape.

## Optional and security boundaries

This server is not a replacement for a hardened public-facing web server. It currently has these constraints:

- HTTP/1.x only; one request per TCP connection, then close.
- No TLS, HTTP/2, HTTP/3, WebSockets, or HTTP keep-alive.
- Chunked request transfer encoding is rejected with `501`
- Request body limit defaults to 10 MiB; header block limit is 64 KiB.
- A fixed worker pool is used (default hardware concurrency, capped at 64) with a bounded pending queue.
- Client read/write socket timeouts are 10 seconds.
- There is no session store, authentication middleware, rate limiter, access-log rotation, graceful shutdown API, or request streaming.
- PSL scripts run with the OS permissions of the `psl` process. File built-ins are not jailed to the document root.

For any public deployment, use a separately maintained TLS-capable reserve proxy, run the process under a dedicated unprivileged account, restrict filesystem permissions, add application-level authentication and rate-limiting, and perform an independent security review. Never execute untrusted PSL code.
