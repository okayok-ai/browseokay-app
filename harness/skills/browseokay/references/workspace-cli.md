# Browseokay Workspace CLI Reference

All subcommands below talk directly to the running Browseokay Chromium main process over `AgentChannel` (`BROWSEOKAY_AGENT_SOCK`, or `--server-name <name>`). They keep UI tabs synchronized and trigger cloud sync where applicable.

## Global Utility Commands

```bash
browseokay --version
browseokay help
browseokay skill [--sdk-path <index.js>]
```

## New Tab Page (`browseokay ntp`)

```bash
browseokay ntp get [--profile <id>] [--pretty]
browseokay ntp sites list [--flat] [--profile <id>] [--pretty]
browseokay ntp sites add --url <url> [--title <title>] [--folder <name>] [--index <n>] [--profile <id>] [--pretty]
browseokay ntp sites remove (--url <url> | --index <n> | --folder <name>) [--profile <id>] [--pretty]
browseokay ntp sites group --name <folder> --urls <u1,u2,...> [--profile <id>] [--pretty]
browseokay ntp sites set (--json <json> | --file <path> | -) [--dedupe] [--profile <id>] [--pretty]
browseokay ntp config set (--json <json> | --key <k> --value <v>) [--profile <id>] [--pretty]
browseokay ntp wallpaper set (--json <json> | --dim <0-70> | --blur <0-20>) [--profile <id>] [--pretty]
browseokay ntp wallpaper clear [--profile <id>] [--pretty]
```

## Bookmarks (`browseokay bookmarks`)

```bash
browseokay bookmarks list [--query <text>] [--parent <id>] [--profile <id>] [--pretty]
browseokay bookmarks add --title <title> [--url <url>] [--parent <id>] [--index <n>] [--profile <id>] [--pretty]
browseokay bookmarks update --id <id> [--title <title>] [--url <url>] [--profile <id>] [--pretty]
browseokay bookmarks move --id <id> [--parent <id>] [--index <n>] [--profile <id>] [--pretty]
browseokay bookmarks remove --id <id> [--recursive] [--profile <id>] [--pretty]
```

## Preferences (`browseokay prefs`)

```bash
browseokay prefs list [--profile <id>] [--pretty]
browseokay prefs get [key] [--profile <id>] [--pretty]
browseokay prefs set <key> <value> [--profile <id>] [--pretty]
```

## User Space Control Overlay (`browseokay control`)

```bash
browseokay control start [--title <text>] [--status <text>] [--space <id>] [--profile <id>] [--ttl <ms>] [--pretty]
browseokay control status <text> [--space <id>] [--pretty]
browseokay control stop [--space <id>] [--profile <id>] [--pretty]
```

## Profile Import (`browseokay import`)

```bash
browseokay import list
browseokay import --browser <chrome|edge|brave|arc> [--profile <dir>]
```
