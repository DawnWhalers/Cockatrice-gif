#!/bin/sh
# Starts Servatrice on Railway.
# 1. Waits for the database.
# 2. Loads the schema the first time, or applies any pending migrations.
# 3. Writes servatrice.ini from environment variables.
# 4. Makes the bot account if it doesn't exist.
#
# Variables:
#   DB_HOST, DB_NAME, DB_USER, DB_PASSWORD   database connection (required)
#   SERVER_NAME                              shown in the client (default "Commander night")
#   BOT_NAME, BOT_PASSWORD                   bot account that skips flood limits (optional;
#                                            its password follows BOT_PASSWORD on each start)
#   REGISTRATION_ENABLED                     true/false (default true)
#   AI_AGENT_ACCOUNTS                        accounts run by an AI agent, as login names separated by
#                                            commas, each with an optional "=operator", for example
#                                            "ClaudeBot=Andy,HelperBot=Andy". The server shows "[AI] " in
#                                            front of their display names and players can't remove it.
#                                            Applied on every start: listed accounts are marked, all others
#                                            unmarked. Unset: the bot account (BOT_NAME) is marked, run by
#                                            AI_OPERATOR if that is set. "none" marks no one.
#   AI_OPERATOR                              who runs the bot account, for the default above (optional)
set -eu

: "${DB_HOST:?DB_HOST is not set}"
: "${DB_PASSWORD:?DB_PASSWORD is not set}"
DB_NAME="${DB_NAME:-servatrice}"
DB_USER="${DB_USER:-servatrice}"
SERVER_NAME="${SERVER_NAME:-Commander night}"
BOT_NAME="${BOT_NAME:-}"
BOT_PASSWORD="${BOT_PASSWORD:-}"
REGISTRATION_ENABLED="${REGISTRATION_ENABLED:-true}"
if [ -z "${AI_AGENT_ACCOUNTS+set}" ]; then
  AI_AGENT_ACCOUNTS="$BOT_NAME"
  if [ -n "$BOT_NAME" ] && [ -n "${AI_OPERATOR:-}" ]; then
    AI_AGENT_ACCOUNTS="$BOT_NAME=$AI_OPERATOR"
  fi
fi

export MYSQL_PWD="$DB_PASSWORD"
db() { mariadb -h "$DB_HOST" -u "$DB_USER" "$DB_NAME" "$@"; }

echo "Waiting for the database at $DB_HOST..."
i=0
until db -e 'SELECT 1' >/dev/null 2>&1; do
  i=$((i + 1))
  if [ "$i" -ge 90 ]; then
    echo "Database not reachable after 3 minutes" >&2
    db -e 'SELECT 1' || true
    exit 1
  fi
  sleep 2
done

if [ -z "$(db -N -e "SHOW TABLES LIKE 'cockatrice_schema_version'")" ]; then
  echo "Loading the database schema..."
  db < /opt/servatrice/servatrice.sql
fi

# Bring an older database up to the schema this build expects, one migration at a time.
# Each file is named servatrice_<from>_to_<to>.sql and ends by updating the version row.
MIGRATIONS_DIR="${MIGRATIONS_DIR:-/opt/servatrice/migrations}"
schema_version() { db -N -e 'SELECT version FROM cockatrice_schema_version LIMIT 1'; }
version=$(schema_version)
while :; do
  from=$(printf '%04d' "$version")
  next=""
  for f in "$MIGRATIONS_DIR"/servatrice_"$from"_to_*.sql; do
    [ -f "$f" ] && next="$f"
  done
  [ -n "$next" ] || break
  echo "Updating the database schema from version $version with $(basename "$next")..."
  db < "$next"
  new_version=$(schema_version)
  if [ "$new_version" = "$version" ]; then
    echo "Migration $(basename "$next") did not change the schema version" >&2
    exit 1
  fi
  version=$new_version
done
echo "Database schema version $version"

# WebSocket listener for browser and phone clients (port 4748). Off unless
# WEBSOCKET_ENABLED=true is set on the Railway service.
# Servatrice takes the WebSocket port from $PORT when it is set, and Railway sets
# $PORT itself, so pin it to the WebSocket port here.
if [ "${WEBSOCKET_ENABLED:-false}" = "true" ]; then
  WEBSOCKET_POOLS=1
  MAX_USERS_WEBSOCKET=25
  export PORT=4748
else
  WEBSOCKET_POOLS=0
  MAX_USERS_WEBSOCKET=0
fi

mkdir -p /data
umask 077
cat > /data/servatrice.ini <<INI
[server]
name="$SERVER_NAME"
id=1
host=any
port=4747
websocket_number_pools=$WEBSOCKET_POOLS
websocket_host=any
websocket_port=4748
writelog=0
clientkeepalive=1
max_player_inactivity_time=120
idleclienttimeout=14400

[authentication]
method=sql
regonly=true

[users]
minnamelength=3
maxnamelength=20
allowlowercase=true
allowuppercase=true
allownumerics=true
allowedpunctuation=_.-
disallowedwords=""
minpasswordlength=8

[registration]
enabled=$REGISTRATION_ENABLED
requireemail=false
requireemailactivation=false

[forgotpassword]
enable=false

[database]
type=mysql
prefix=cockatrice
hostname=$DB_HOST
database=$DB_NAME
user=$DB_USER
password=$DB_PASSWORD

[rooms]
method=config
roomlist\size=3
roomlist\1\name="Commander"
roomlist\1\description="Our Commander games"
roomlist\1\permissionlevel=none
roomlist\1\privilegelevel=none
roomlist\1\autojoin=true
roomlist\1\joinmessage=""
roomlist\1\chathistorysize=100
roomlist\1\game_types\size=2
roomlist\1\game_types\1\name="Commander"
roomlist\1\game_types\2\name="Other"
roomlist\2\name="Draft"
roomlist\2\description="Booster drafts: the host picks each pack's set"
roomlist\2\permissionlevel=none
roomlist\2\privilegelevel=none
roomlist\2\autojoin=false
roomlist\2\joinmessage=""
roomlist\2\chathistorysize=100
roomlist\2\game_types\size=2
roomlist\2\game_types\1\name="Booster draft"
roomlist\2\game_types\1\draft=set_draft
roomlist\2\game_types\2\name="Commander draft"
roomlist\2\game_types\2\draft=commander_draft
roomlist\3\name="Cube"
roomlist\3\description="Cube drafts, Commander cubes too"
roomlist\3\permissionlevel=none
roomlist\3\privilegelevel=none
roomlist\3\autojoin=false
roomlist\3\joinmessage=""
roomlist\3\chathistorysize=100
roomlist\3\game_types\size=2
roomlist\3\game_types\1\name="Cube"
roomlist\3\game_types\1\draft=cube
roomlist\3\game_types\2\name="Commander cube"
roomlist\3\game_types\2\draft=commander_cube

[game]
max_game_inactivity_time=600
store_replays=true
allow_create_as_judge=false

[security]
; Railway's TCP proxy may show every player as coming from the same address,
; so the per-address limits are set high.
enable_max_user_limit=true
max_users_total=25
max_users_tcp=25
max_users_websocket=$MAX_USERS_WEBSOCKET
max_users_per_address=25
max_registrations_per_ip=50
max_games_per_user=5
rate_limit_exempt_users="$BOT_NAME"
INI

if [ -n "$BOT_NAME" ] && [ -n "$BOT_PASSWORD" ]; then
  BOT_HASH=$(BOT_PASSWORD="$BOT_PASSWORD" python3 -c '
import os, hashlib, base64, secrets, string
salt = "".join(secrets.choice(string.ascii_letters + string.digits) for _ in range(16))
h = (salt + os.environ["BOT_PASSWORD"]).encode()
for _ in range(1000):
    h = hashlib.sha512(h).digest()
print(salt + base64.b64encode(h).decode())')
  BOT_SQL_NAME=$(printf '%s' "$BOT_NAME" | sed "s/'/''/g")
  db <<SQL
INSERT INTO cockatrice_users (admin, name, realname, password_sha512, email, country, avatar_bmp,
  registrationDate, active, clientid, adminnotes, privlevel, privlevelStartDate, privlevelEndDate, passwordLastChangedDate)
VALUES (0, '$BOT_SQL_NAME', 'Claude', '$BOT_HASH', '', 'us', '', NOW(), 1, '', 'Bot seat for Claude', 'NONE', NOW(), NOW(), NOW())
ON DUPLICATE KEY UPDATE password_sha512 = VALUES(password_sha512);
SQL
fi

# Mark the AI agent accounts, and only those (see ai_agents.py).
AI_AGENT_ACCOUNTS="$AI_AGENT_ACCOUNTS" python3 /opt/servatrice/ai_agents.py | db -N

unset MYSQL_PWD
exec servatrice --config /data/servatrice.ini --log-to-console
