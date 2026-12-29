# SocketChat

A C++17 chat for local networks. The Linux server uses TCP sockets, OpenSSL and libsodium. The Qt 6 client supports a shared room, private conversations and file transfers up to 5 MiB. TLS protects each connection. The server can read messages.

## Local demo

Install CMake, a C++17 compiler, Make, pkg-config, OpenSSL 3 or newer, libsodium and Qt 6 Widgets and Network. On Arch Linux these are available as `cmake gcc make pkgconf openssl libsodium qt6-base`.

```sh
./demo.sh
```

Register a different name in each window. Select a user for a private conversation or choose the shared room. The demo listens on 127.0.0.1:45454 and stops the server when both windows close.

## LAN

```sh
cmake -S . -B build
cmake --build build --parallel 4
./certificate.sh data
./build/chat-server 192.168.1.10 45454 data
```

Replace the example IP with the server's LAN address. Give clients a trusted copy of **server.crt** only. Keep **server.key** on the server. On each client run `./build/SocketChat 192.168.1.10 45454 /path/to/server.crt`. The client checks the certificate before sending credentials.

Use `-DBUILD_GUI=OFF` for a server without Qt or `-DBUILD_SERVER=OFF` for a client-only build. Run `ctest --test-dir build --output-on-failure` with Python 3 to test the server on loopback.

Accounts persist in `data/users.db` as Argon2id hashes. The local `data/chat.log` records public text, connection events and transfer metadata. Private messages are logged by sender and recipient only. Files stay in a limited client cache until saved or evicted. There is no offline delivery.
