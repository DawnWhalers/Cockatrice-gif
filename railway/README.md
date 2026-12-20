# Cockatrice server on Railway

This folder runs the Commander version of Servatrice on Railway, with MariaDB and a daily backup.

## Services (one Railway project)

| Service | Source | Settings |
|---|---|---|
| `db` | image `mariadb:11.4` | Volume at `/var/lib/mysql`. Start command below. Variables `MARIADB_ROOT_PASSWORD`, `MARIADB_DATABASE=servatrice`, `MARIADB_USER=servatrice`, `MARIADB_PASSWORD`. |
| `servatrice` | this repo, branch `railway-server` | Variable `RAILWAY_DOCKERFILE_PATH=railway/Dockerfile`. TCP proxy to port 4747. Variables listed in `entrypoint.sh`. |
| `backup` | image `mariadb:11.4` | Cron `15 9 * * *` (4:15 AM New York in winter). Volume at `/backups`. Start command below. Variables `DB_HOST=db.railway.internal`, `MYSQL_PWD` = the root password. |

Database start command:

```
docker-entrypoint.sh mariadbd --datadir=/var/lib/mysql/data --sql-mode= --character-set-server=utf8mb4 --collation-server=utf8mb4_unicode_ci --bind-address=* --innodb-buffer-pool-size=32M --performance-schema=OFF
```

`--sql-mode=` is needed by the Servatrice schema. The data directory is a folder inside the volume so the volume's `lost+found` doesn't get in the way.

Backup start command (keeps 14 days):

```
/bin/sh -c 'set -e; mkdir -p /backups; f=/backups/servatrice-$(date +%Y-%m-%d-%H%M).sql; mariadb-dump -h "$DB_HOST" -u root --single-transaction servatrice > "$f.part"; mv "$f.part" "$f"; gzip "$f"; find /backups -name "*.sql.gz" -mtime +14 -delete; ls -lh /backups'
```

## What the server does on start

`entrypoint.sh` waits for the database, loads `servatrice/servatrice.sql` the first time, writes `servatrice.ini` from the variables, and creates or updates the bot account (`BOT_NAME`, `BOT_PASSWORD`). The bot account skips the chat and game command flood limits; everyone else keeps them.

## Connecting

Players use the TCP proxy's host and port from the Railway dashboard (servatrice service, Settings, Networking). A custom hostname can be a CNAME to the proxy host, but the port stays Railway's. Accounts are made with the Register button on the client's connect screen. To stop new sign-ups, set `REGISTRATION_ENABLED=false`.

## Restore a backup

Run this in the backup service's shell (or a one-off deploy with the same variables and volume), choosing the file:

```
gunzip -c /backups/servatrice-YYYY-MM-DD-HHMM.sql.gz | mariadb -h "$DB_HOST" -u root servatrice
```

Then restart the servatrice service.

## Make someone an admin

In the db service's shell: `mariadb -u root -p servatrice -e "UPDATE cockatrice_users SET admin=1 WHERE name='NAME'"`, then restart servatrice.
