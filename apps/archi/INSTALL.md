# Install the ArchiMate 4 editor on a small server

Written for an agent (or a person) with root on the server. It sets up `https://archi.mihai-safta.dev`.
The editor is one Node process with one dependency. It keeps each model in its own SQLite file and
needs no database server, no build step and no Docker.

**Needs:** Linux with systemd, x64 or arm64, about 200 MB of free RAM, 1 GB of free disk plus
the models (a model with 100,000 components takes about 60 MB), and ports 80 and 443 reachable.

**Before you change anything,** look at what is already on the server, and ask the owner before
stopping or replacing something you did not install:

```sh
ss -ltnp                                   # what listens on 80, 443 and 8787?
systemctl list-units --type=service --state=running
df -h /opt /var; free -m
```

If 8787 is taken, choose another port and use it in the unit file and in the proxy settings.

## 1. DNS

`archi.mihai-safta.dev` needs an A record (and AAAA, if the server has IPv6) with this server's
address. Check with `getent ahosts archi.mihai-safta.dev`. If the record is missing and you
cannot add it, ask the owner. The remaining steps work without it, except the certificate.

If the domain is proxied by Cloudflare (orange cloud), that works too, with SSL mode "Full (strict)".

## 2. Code and Node

This uses its own copy of Node, so other programs on the server are not affected.

```sh
set -e
id archi >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin archi
mkdir -p /opt/archi-editor/node && cd /opt/archi-editor

V=v24.24.0
case "$(uname -m)" in x86_64) A=x64 ;; aarch64) A=arm64 ;; *) echo "no Node build for $(uname -m)"; exit 1 ;; esac
F=node-$V-linux-$A.tar.xz
curl -fsSLO "https://nodejs.org/dist/$V/$F"
curl -fsSL "https://nodejs.org/dist/$V/SHASUMS256.txt" | grep " $F\$" | sha256sum -c
tar -xJf "$F" -C node --strip-components=1 && rm "$F"

git clone https://github.com/saftacatalinmihai/libs-and-skills repo
cd repo
# Until pull request 2 is merged, the editor is only on this branch:
[ -f apps/archi/server/main.js ] || git checkout claude/project-thread-pilpee
cd apps/archi
PATH=/opt/archi-editor/node/bin:$PATH npm ci --omit=dev
```

Everything under `/opt/archi-editor` stays owned by root. The service can read it but not change it.

## 3. Service and nightly backup

```sh
cp deploy/archi-editor.service deploy/archi-editor-backup.service deploy/archi-editor-backup.timer /etc/systemd/system/
install -d -o archi -g archi -m 700 /var/backups/archi-editor
systemctl daemon-reload
systemctl enable --now archi-editor archi-editor-backup.timer
/opt/archi-editor/node/bin/node tools/check-live.mjs http://127.0.0.1:8787      # five times "ok"
```

If it does not start: `journalctl -u archi-editor -n 50`. If the server's systemd is old and
refuses one of the protection settings, remove that one line, not the others.

## 4. Web server and certificate

The editor listens on 127.0.0.1 only. Something in front has to handle TLS and pass WebSockets on.
Add the site to the web server that is already there. If there is none, use Caddy.

- **Caddy:** add the block in `deploy/Caddyfile` to `/etc/caddy/Caddyfile`, then `caddy validate --adapter caddyfile --config /etc/caddy/Caddyfile && systemctl reload caddy`. It gets the certificate by itself.
- **nginx:** copy `deploy/nginx.conf` to `/etc/nginx/conf.d/archi-editor.conf`, then `nginx -t && systemctl reload nginx && certbot --nginx -d archi.mihai-safta.dev`.
- **Another one (Traefik, Apache, a tunnel):** send all of `archi.mihai-safta.dev` to `http://127.0.0.1:8787`, pass WebSocket upgrades on, append the visitor's address to `X-Forwarded-For`, and leave `Authorization` and `Content-Encoding` alone. From inside a container, 127.0.0.1 is the container: see the settings below.

## 5. Check

```sh
/opt/archi-editor/node/bin/node /opt/archi-editor/repo/apps/archi/tools/check-live.mjs https://archi.mihai-safta.dev
systemctl start archi-editor-backup && journalctl -u archi-editor-backup -n 3 --no-pager
systemctl show archi-editor -p MemoryCurrent -p CPUUsageNSec
```

Then open the site in two browser windows, choose "Open the example", share the link with the
second window, and move something. Report the output of the first command to the owner.

## Settings

Set in `archi-editor.service`. After a change: `systemctl daemon-reload && systemctl restart archi-editor`.

| | |
|---|---|
| `PORT`, `HOST` | where it listens, normally 8787 on 127.0.0.1. For a proxy in a container, use the address of the container bridge, never a public one |
| `DATA_DIR` | the models, one `.db` file each |
| `TRUST_PROXY=1` | believe the last `X-Forwarded-For` address. It is used to limit new models to 20 a minute per address. Leave it out if visitors can reach the port directly |

## Later

**Update.** People stay on the page and reconnect by themselves; unsaved edits are sent again.

```sh
cd /opt/archi-editor/repo && git pull --ff-only
cd apps/archi && PATH=/opt/archi-editor/node/bin:$PATH npm ci --omit=dev
systemctl restart archi-editor
```

After pull request 2 is merged, run `git checkout main` once before this.

**Restore a model.** Its id is the part of its link after `/m/`.

```sh
systemctl stop archi-editor
cd /var/lib/archi-editor && mkdir -p /root/replaced && mv ID.* /root/replaced/
install -o archi -g archi -m 600 /var/backups/archi-editor/ID.db .
systemctl start archi-editor
```

The nightly backup is on the same disk and keeps one copy of each model. Copy
`/var/backups/archi-editor` to another machine if the models matter.

**Who can get in.** There are no accounts. A model opens only with its link, but anyone who knows
the address can create new ones. To allow that only to people with a password, protect
`POST /api/models` and nothing else, since the editor uses the `Authorization` header itself. In Caddy
(before version 2.8 the directive is called `basicauth`; make the hash with `caddy hash-password`):

```
archi.mihai-safta.dev {
	@create {
		method POST
		path /api/models
	}
	basic_auth @create {
		NAME HASH
	}
	reverse_proxy 127.0.0.1:8787
}
```

`tools/check-live.mjs` then stops at "new model" with 401, which is expected.

**Remove.** `systemctl disable --now archi-editor archi-editor-backup.timer`, then delete the unit
files, `/opt/archi-editor` and the web server block. `/var/lib/archi-editor` holds the models, so ask the owner first.
