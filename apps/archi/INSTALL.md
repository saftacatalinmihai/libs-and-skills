# Install the ArchiMate 4 editor on a small server

Written for an agent (or a person) with root on the server. It sets up `https://archi.mihai-safta.dev`.
The editor is one C program that is compiled on the server. It keeps each model in its own SQLite
file and needs no database server, no Node and no Docker.

**Needs:** Linux with systemd, x64 or arm64. A few MB of RAM when idle, 100–200 MB with thousands
of visitors, and disk for the models (100,000 components take about 60 MB). The commands below
are for Debian and Ubuntu.

**Before you change anything,** look at what is already on the server, and ask the owner before
stopping or replacing something you did not install. On the owner's server Delve runs on port 8787
behind a Cloudflare Tunnel, so this editor uses 8788 and leaves both alone.

```sh
ss -ltnp                                   # what listens on 80, 443, 8787 and 8788?
systemctl list-units --type=service --state=running; systemctl --user list-units --type=service --state=running
ps aux | grep '[c]loudflared'              # how is the tunnel started?
df -h /opt /var; free -m
```

If 8788 is taken, choose another port and use it everywhere below.

## 1. Build

```sh
set -e
apt-get install -y git gcc make curl libsqlite3-dev zlib1g-dev
id archi >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin archi
mkdir -p /opt/archi-editor && cd /opt/archi-editor
git clone https://github.com/saftacatalinmihai/libs-and-skills repo
cd repo
# Until pull request 2 is merged, the editor is only on this branch:
[ -f apps/archi/server/main.c ] || git checkout claude/project-thread-pilpee
cd apps/archi && make
```

Building takes a few seconds. Everything under `/opt/archi-editor` stays owned by root. The
service can read it but not change it.

If the earlier Node version of this editor is installed, keep `/var/lib/archi-editor`: the new
server opens the same files. Replace the two unit files as below, change the port in the web
server's or tunnel's settings to 8788, and delete `/opt/archi-editor/node` at the end.

## 2. Service and nightly backup

```sh
cp deploy/archi-editor.service deploy/archi-editor-backup.service deploy/archi-editor-backup.timer /etc/systemd/system/
install -d -o archi -g archi -m 700 /var/backups/archi-editor
systemctl daemon-reload
systemctl enable archi-editor archi-editor-backup.timer
systemctl restart archi-editor archi-editor-backup.timer
sleep 1; tools/check-live.sh http://127.0.0.1:8788      # five times "ok"
```

If it does not start: `journalctl -u archi-editor -n 50`. If the server's systemd refuses one of
the protection settings, remove that one line, not the others.

## 3. Make it public

The editor listens on 127.0.0.1 only. Something in front has to handle TLS and pass WebSockets on.
Use what is already there.

**Cloudflare Tunnel** (what Delve uses). First find out which kind it is.

- *`cloudflared` runs with a config file* (`cloudflared tunnel run`, often `~/.cloudflared/config.yml` or `/etc/cloudflared/config.yml`). Make a copy of the file, then add these two lines above the last rule, the one without a hostname:

  ```yaml
    - hostname: archi.mihai-safta.dev
      service: http://127.0.0.1:8788
  ```

  Then, as the user who owns the tunnel, with the tunnel's own name and config file:

  ```sh
  cloudflared tunnel --config CONFIG ingress validate
  cloudflared tunnel --config CONFIG ingress rule https://archi.mihai-safta.dev     # must show port 8788
  cloudflared tunnel route dns TUNNEL archi.mihai-safta.dev
  ```

  Restart the service that runs `cloudflared`. This interrupts Delve's players for a few seconds, so ask the owner for a good moment.
- *`cloudflared` runs with a token* (`tunnel run --token …`). The owner adds the route in the Cloudflare dashboard, on the page of that tunnel: a published application with hostname `archi.mihai-safta.dev` and service `http://127.0.0.1:8788`. Cloudflare makes the DNS record by itself and nothing has to be restarted.

A DNS record for `archi.mihai-safta.dev` that points somewhere else has to go first. Ask before you delete it.

**A web server instead of a tunnel.** `archi.mihai-safta.dev` needs an A (and AAAA) record with this server's address, and ports 80 and 443 must be reachable.

- *Caddy:* add the block in `deploy/Caddyfile` to `/etc/caddy/Caddyfile`, then `caddy validate --adapter caddyfile --config /etc/caddy/Caddyfile && systemctl reload caddy`. It gets the certificate by itself.
- *nginx:* copy `deploy/nginx.conf` to `/etc/nginx/conf.d/archi-editor.conf`, then `nginx -t && systemctl reload nginx && certbot --nginx -d archi.mihai-safta.dev`.
- *Another one:* send the whole hostname to `http://127.0.0.1:8788`, pass WebSocket upgrades on, append the visitor's address to `X-Forwarded-For`, and leave `Authorization`, `Content-Encoding` and `Sec-WebSocket-Extensions` alone.

## 4. Check

```sh
/opt/archi-editor/repo/apps/archi/tools/check-live.sh https://archi.mihai-safta.dev
systemctl start archi-editor-backup && journalctl -u archi-editor-backup -n 3 --no-pager
systemctl show archi-editor -p MemoryCurrent -p CPUUsageNSec
```

Then open the site in two browser windows, choose "Open the example", share the link with the
second window, and move something. Report the output of the first command to the owner.

## Settings

Set in `archi-editor.service`. After a change: `systemctl daemon-reload && systemctl restart archi-editor`.

| | |
|---|---|
| `PORT`, `HOST` | where it listens, 8788 on 127.0.0.1. For a proxy in a container, use the address of the container bridge, never a public one |
| `DATA_DIR` | the models, one `.db` file each |
| `TRUST_PROXY=1` | believe the last `X-Forwarded-For` address. It is used to limit new models to 20 a minute per address. Leave it out if visitors can reach the port directly |
| `CURSOR_KB=4000` | the most that all live cursors together may send, in kB per second. In a crowd they update less often to stay below it. Lower it if something else needs the server's upload |

**For more than about 25,000 visitors at once:** a tunnel or proxy on the same machine runs out of
local ports. Cloudflare recommends `sysctl -w net.ipv4.ip_local_port_range="11000 60999"` and at least
70,000 open files for `cloudflared`.

## Later

**Update.** People stay on the page and reconnect by themselves; unsaved edits are sent again.

```sh
cd /opt/archi-editor/repo && git pull --ff-only && make -C apps/archi && systemctl restart archi-editor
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
	reverse_proxy 127.0.0.1:8788
}
```

`tools/check-live.sh` then stops at "new model" with 401, which is expected.

**Remove.** `systemctl disable --now archi-editor archi-editor-backup.timer`, then delete the unit
files, `/opt/archi-editor` and the hostname in the tunnel or web server. `/var/lib/archi-editor` holds the models, so ask the owner first.
