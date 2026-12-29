"""Prints the SQL that marks the AI agent accounts named in AI_AGENT_ACCOUNTS, and unmarks all others.

AI_AGENT_ACCOUNTS is a comma-separated list of login names, each with an optional "=operator",
for example "ClaudeBot=Andy,HelperBot=Andy". "none" or an empty value marks no one.
Names and operators are checked here, so nothing else reaches the SQL.
"""
import os
import re
import sys


def quote(text):
    return "'" + text.replace("'", "''") + "'"


def main():
    spec = os.environ.get("AI_AGENT_ACCOUNTS", "").strip()
    entries = [] if spec.lower() in ("", "none") else [e.strip() for e in spec.split(",") if e.strip()]
    print("UPDATE cockatrice_users SET ai_agent = 0, ai_operator = NULL;")
    for entry in entries:
        name, _, operator = entry.partition("=")
        name, operator = name.strip(), operator.strip()
        if not re.fullmatch(r"[A-Za-z0-9_.-]{1,64}", name):
            print(f"Skipping AI agent account {entry!r}: that isn't a login name", file=sys.stderr)
            continue
        if operator and not re.fullmatch(r"[A-Za-z0-9 _.'-]{1,64}", operator):
            print(f"Skipping the operator for {name}: use letters, numbers, spaces and . _ - ' only", file=sys.stderr)
            operator = ""
        op = quote(operator) if operator else "NULL"
        print(f"UPDATE cockatrice_users SET ai_agent = 1, ai_operator = {op} WHERE name = {quote(name)};")
        print(
            f"SELECT IF(ROW_COUNT() = 0, {quote('No account named ' + name + ' yet; it is marked once it exists and the server restarts.')}, "
            f"{quote('Marked ' + name + ' as an AI agent.')});"
        )


if __name__ == "__main__":
    main()
