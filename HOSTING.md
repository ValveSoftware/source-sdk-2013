# Hosting on Windows Without Port Forwarding (Steam Networking / FakeIP)

Uses Valve's built-in Steam Datagram Relay (SDR) in **Source SDK Base 2013 Multiplayer** (64-bit). No router port forwarding and no extra software for friends.

## 1. Set Launch Options in Steam

1. In Steam, right-click the mod in your Library -> **Properties...**
2. Under **General -> Launch Options**, enter:
   ```text
   -console -enablefakeip
   ```
3. Launch the mod.

## 2. Start the Server

Open the developer console (`~`) and run:

```text
sv_use_steam_networking 1
sv_lan 0
sv_password mysecret
map dm_lockdown
```

- Replace `mysecret` with whatever password you want (or omit `sv_password` if you don't want one).
- Replace `dm_lockdown` with any map you want to play.
- If you start a server from the **Create Server** menu instead and it resets `sv_lan` to `1`, run `sv_lan 0` followed by `changelevel dm_lockdown` in console.

## 3. Grab the FakeIP Address

Look in the console output for a line like:

```text
FakeIP allocation succeeded: 169.254.xxx.xxx:xxxxx
```

Send that `169.254.xxx.xxx:xxxxx` address to your friends.

> Note: The FakeIP and port change every time you restart the server.

## 4. Friends Connect

In their developer console (`~`), friends run:

```text
password mysecret
connect 169.254.xxx.xxx:xxxxx
```

(Omit the `password` line if you didn't set one.)

## Troubleshooting

- **Stale FakeIP / allocation failed after restarting a server:** Restart Steam and launch the mod again.
- **No console (`~`) key:** Make sure `-console` is in Launch Options, or enable **Options -> Keyboard -> Advanced -> Enable developer console**.
- **If Windows Firewall prompts** when you load a map, allow access (Private/Public as appropriate).
