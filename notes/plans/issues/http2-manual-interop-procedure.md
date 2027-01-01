# HTTP/2 client: the manual interop and fingerprint procedures (design §8.4)

**Date:** 2026-12-25. **Status:** written by S8.3. The interop half was run three times on 2026-12-25 (§4). The fingerprint
half was run by the maintainer on 2026-12-27, whose own run the maintainer's decision of 2026-12-25 kept it for, and
found nothing: for each profile the endpoint saw exactly what its report says was sent (§5.1). Design §8.4's
optional libFuzzer harnesses were not built. Every run's output is under `http2-l0-state/logs/l8/s8-3/interop/`.

## 1. Why

The suite tests the client against the library's own HTTP/2 peer (`utests/baselib/Http2TestServer.h`) and in-process
HTTP/1.1 servers. A misreading of an RFC which that peer shares passes every case. This procedure puts bl-tool's
`httpclient request` (S8.2) in front of two servers written by others, nginx and nghttpd, and §5 puts each browser
profile in front of an endpoint which reports what it saw.

## 2. The servers

One container: Ubuntu 24.04 with its own `nginx` and `nghttp2-server` packages, a throwaway CA and a certificate for
`localhost`, and five ports published on the host's loopback only. Nothing is installed on the host.

```sh
docker run -d --name bl-interop \
    -p 127.0.0.1:18443:18443 -p 127.0.0.1:18080:18080 -p 127.0.0.1:18081:18081 \
    -p 127.0.0.1:18444:18444 -p 127.0.0.1:18082:18082 \
    ubuntu:24.04 sleep infinity
docker exec bl-interop bash -c 'apt-get update -qq && DEBIAN_FRONTEND=noninteractive \
    apt-get install -y -qq --no-install-recommends nginx nghttp2-server openssl ca-certificates'
```

The certificates and the content, made inside the container in `/interop`:

```sh
mkdir -p /interop/www && cd /interop
openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 7 -subj "/CN=bl-interop CA" \
    -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign"
openssl req -newkey rsa:2048 -nodes -keyout server.key -out server.csr -subj "/CN=localhost"
printf "subjectAltName=DNS:localhost,IP:127.0.0.1\nextendedKeyUsage=serverAuth\n" > server.ext
printf "keyUsage=critical,digitalSignature,keyEncipherment\n" >> server.ext
openssl x509 -req -in server.csr -CA ca.pem -CAkey ca.key -CAcreateserial -out server.pem -days 7 \
    -extfile server.ext
printf "hello from the interop servers\n" > www/index.html
head -c 4194304 /dev/urandom > www/big.bin
sha256sum www/big.bin
```

nginx, as `/etc/nginx/conf.d/interop.conf`. Ubuntu 24.04's nginx is 1.24, which takes `http2` as a `listen`
parameter: on a TLS listener it offers `h2` and `http/1.1` by ALPN, and on a cleartext one it speaks HTTP/2 by prior
knowledge only.

```nginx
server {
    listen 18443 ssl http2;
    server_name localhost;
    ssl_certificate     /interop/server.pem;
    ssl_certificate_key /interop/server.key;
    root /interop/www;
}

server {
    listen 18080 http2;
    root /interop/www;
}

server {
    listen 18081;
    root /interop/www;
}
```

Then the servers, and the CA for bl-tool's `--verify-root-ca`:

```sh
docker exec bl-interop nginx
docker exec -d bl-interop bash -c 'nghttpd --htdocs=/interop/www -v 18444 /interop/server.key /interop/server.pem \
    > /interop/nghttpd-tls.log 2>&1'
docker exec -d bl-interop bash -c 'nghttpd --no-tls --htdocs=/interop/www -v 18082 > /interop/nghttpd-h2c.log 2>&1'
docker cp bl-interop:/interop/ca.pem .
```

Teardown is `docker rm -f bl-interop`.

## 3. The runs

Each is `bl-tool httpclient request` followed by the options shown, where `TLS` stands for
`--ssl --verify-root-ca ca.pem --host localhost`. A download is checked by comparing the SHA-256 of `--out`'s file
with the served file's.

| # | Server | Options | Expected |
|---|---|---|---|
| 1 | nginx | `TLS --port 18443 --path /` | `HTTP status 200 over HTTP/2, ALPN h2` |
| 2 | nginx | `TLS --port 18443 --path / --alpn http/1.1` | 200 over HTTP/1.1, ALPN `http/1.1` |
| 3 | nginx | `TLS --port 18443 --path /big.bin --out big.out` | over HTTP/2; the file equals `big.bin` |
| 4 | nginx | as 3, with `--alpn http/1.1` | over HTTP/1.1; equal |
| 5 | nginx | `TLS --port 18443 --path /missing` | 404 over HTTP/2, and the command exits 1 |
| 6 | nginx | `--host localhost --port 18080 --path / --h2c` | 200 over HTTP/2, with no ALPN |
| 7 | nginx | as 6, `--path /big.bin --out big.out` | equal |
| 8 | nginx | `--host localhost --port 18081 --path /` | 200 over HTTP/1.1, with no ALPN |
| 9 | nginx | as 8, `--path /big.bin --out big.out` | equal |
| 10 | nghttpd | `TLS --port 18444 --path /` | 200 over HTTP/2, ALPN h2 |
| 11 | nghttpd | as 10, `--path /big.bin --out big.out` | equal |
| 12 | nghttpd | `TLS --port 18444 --path /index.html --method POST --in body.bin`, a 1 MiB body | 200 over HTTP/2 |
| 13 | nghttpd | `TLS --port 18444 --path / --alpn http/1.1` | the request fails: nghttpd speaks only `h2` |
| 14 | nghttpd | `--host localhost --port 18082 --path / --h2c` | 200 over HTTP/2, with no ALPN |
| 15 | nghttpd | as 14, `--path /big.bin --out big.out` | equal |
| 16-19 | nginx | `TLS --port 18443 --path / --profile <family> --report`, for chrome, edge, firefox and safari | 200 over HTTP/2, and the profile's fidelity report |
| 20 | nghttpd | `TLS --port 18444 --path / --profile chrome --report` | the same |

The servers' own records check the other side: nginx's `/var/log/nginx/access.log` names each request's protocol and
the bytes sent, and `nghttpd -v` logs every frame.

## 4. The runs of 2026-12-25

On this repository's a64 Linux host, with bl-tool built at gcc release. The container came from the host's local
`ubuntu:latest`, an amd64 image run under emulation, Ubuntu 24.04.3 (`os-release.txt`); nginx was
`1.24.0-2ubuntu7.23` and nghttpd `1.59.0-1ubuntu0.5` (`setup.log`).
- **The first run, at `cf53e29`** (`runs-1-at-cf53e29.log`). Every run went as expected but the downloads. Each of the
  six saved files was one byte longer than `big.bin`, and its SHA-256 was that of `big.bin` followed by one newline,
  identical on all six paths. So the client had received every body byte for byte, over HTTP/2, h2c and HTTP/1.1
  alike. The extra byte was S8.2's `--out`: it wrote the body line by line through the old command's routine, which
  ends a body that lacks a final newline with one.
- **Decided by the maintainer on 2026-12-25:** the command writes the body exactly as it was received. S8.3 made the
  change (`issues/l8-s8-2-bl-tool-command-design.md` §3.5), and `HttpClient_BodyIsWrittenByteForByteTests` pins it.
- **The second run, with the change** (`runs-2-with-the-fix.log`). All six downloads are 4,194,304 bytes and equal
  `big.bin`. Runs 5 and 13 exit 1, as expected, and the other eighteen exit 0.
- **The third run, with bl-tool built at gcc release from the change as reviewed** (`runs-3-final.log`): the same.
- **Run 13** fails as it should, and fast. nghttpd completes the handshake without selecting a protocol, logs "Client
  did not advertise HTTP/2 protocol", and closes. The request task answers the close with `HttpException`, "The HTTP
  request failed", `generic:71`. bl-tool prints its generic error and exits 1, with the detail under `--debug`, as
  S8.2's note decided for a transport failure (`alpn-refusal-final--verbose.log` and
  `alpn-refusal-final--debug.log`, each with its command line).
  - *Since CS-21, 2026-12-26:* bl-tool says such a failure in one line instead, with its cause, and the chain stays
    under `--debug` (`issues/cs21-default-windows-and-bl-tool-failures-design.md` §2.2). Run 13 was not run again with
    it. The same change-set makes every connection under no browser profile advertise Chrome's receive windows, so
    the one-entry SETTINGS of the unprofiled runs in `nghttpd-tls-all.log` are what the client sent before it.
- **The servers' logs, copied after the last run,** cover every run (`nginx-access-all.log`, `nghttpd-tls-all.log`,
  `nghttpd-h2c-all.log`). nginx's names `HTTP/2.0` and `HTTP/1.1` where the table expects them, and 4,194,304 bytes
  for each download.
- **Each profile's report** printed: its grade, the negotiated TLS and its JA3, the HTTP/2 fingerprint, every knob's
  state and the profile's deviations.

## 5. The fingerprint against an echo endpoint (run on 2026-12-27, §5.1)

Kept for the maintainer's own run, by the maintainer's decision of 2026-12-25: the request goes to a third party,
which sees the host's address. The endpoint is the maintainer's to choose.
- **The endpoint** answers with what it saw: the ClientHello's JA3, or JA4, and the HTTP/2 fingerprint.
- **For each family,** chrome, edge, firefox and safari: `bl-tool httpclient request --ssl --host <endpoint> --path
  <its path> --verify-root-ca <the endpoint's root, PEM> --profile <family> --report`.
- **The root.** The client trusts only the roots bundled in `crypto/TrustedRoots.h` and those given, never the
  platform's store (`CryptoBase.h:1470-1474`). So the endpoint's root must be given, unless it is one of the seven.
- **Compare** the endpoint's JA3 or JA4 with the report's `tls:` line, and its HTTP/2 fingerprint with the report's
  `http2:` line. A difference which the profile's deviation list does not name is a finding.
- **What it cannot show:** JA3 and JA4 drop GREASE, so the comparison says nothing about GREASE, which the library
  never sends (the traceability record's D23).

### 5.1 The run of 2026-12-27

By the maintainer, on this repository's a64 Linux host, with the clang release bl-tool of CS-21's tree (`39b01ba`),
against `tls.peet.ws`'s `/api/all`. That endpoint answers with the JA3 and JA4 of the ClientHello it received and the
HTTP/2 fingerprint of the frames, and the root `--verify-root-ca` took came from the host's certificate store. The
evidence, with the client's address removed, is `fingerprint-2026-12-27/`: each family's output, and
`compare.txt`, which sets the endpoint's values beside the report's (made by `compare.py`, beside it). The endpoint's
body has no final newline, so each report's first line follows the body's closing brace, as standard output carries
the body exactly.
- **No finding.** For each family the endpoint saw exactly what the report says was sent: the JA3, its hash, the JA4
  and the HTTP/2 fingerprint, sixteen values of sixteen. Every request went over HTTP/2 and TLS 1.3, and carried the
  profile's user agent.

| Family | The JA4 the endpoint saw | The HTTP/2 fingerprint it saw |
|---|---|---|
| chrome | `t13d1513h2_8daaf6152771_814117079121` | `1:65536;2:0;4:6291456;6:262144\|15663105\|0\|m,a,s,p` |
| edge | as chrome's | as chrome's |
| firefox | `t13d1713h2_5b57614c22b0_6427e7c4fb54` | `1:65536;2:0;4:131072;5:16384\|12517377\|0\|m,p,a,s` |
| safari | `t13d1712h2_5b57614c22b0_363650bf9bb3` | `2:0;3:100;4:2097152;9:1\|10420225\|0\|m,s,a,p` |

- **The fields are a fetch's.** The endpoint also showed each request's HEADERS frame, its fields in the profile's
  order. bl-tool sends every request as the fetch kind, `ClientRequest`'s default (`ClientTypes.h:399`), since the
  command has no option for another, so they are a same-origin fetch's: `sec-fetch-mode: cors`,
  `sec-fetch-dest: empty` and `accept: */*`.
- **What the run does not compare.** No browser visited the endpoint, so each report's deviations stand as it states
  them, unmeasured against the browser. Among them are the extensions the report names as not sent, which JA4 counts
  (13 for chrome, where its recording has 16), and the absent GREASE. The endpoint's TCP fingerprint was Linux's under
  every profile, since it is the host's; design §6.1 puts the TCP/IP layer out of scope.
- **Before it,** two requests to `www.cloudflare.com`'s `/cdn-cgi/trace`, which reports what the server received:
  HTTP/2, TLS 1.3 and the key exchange X25519MLKEM768. With no profile, no user agent was sent: the session adds none
  of its own, and bl-tool sets one only under `--agent` (`commands/HttpClient.h:740-749`). Under `--profile chrome`,
  Chrome's was (`2026-12-27-maintainer-cloudflare-trace.txt`, `...-chrome.txt`).
- **After it,** a download from a public site: `https://storage.swblocks.net/index.html` with bl-tool's `--out` and
  with curl's `-o`, 200 over HTTP/2, and the two files identical (`2026-12-27-maintainer-storage-download.txt`).

## 6. Fuzzing

Design §8.4 names libFuzzer harnesses as an optional target. None was built.
