# Security policy

## Supported versions

Only the latest release receives fixes.

## Reporting a vulnerability

Please do not open a public issue. Use GitHub's private reporting instead: on the repository page, open the
**Security** tab and choose **Report a vulnerability**. Include the Rivage version (`rivage --version`), how you
installed it (AppImage, distribution package, built from source) and the steps to reproduce.

This is a spare-time project: reports are handled as soon as possible, without a guaranteed response time.

## What Rivage handles

- It talks to a `transmission-daemon` over HTTP, or HTTPS through a reverse proxy. Transmission itself has no TLS:
  without HTTPS, the RPC credentials travel in clear text, which the settings dialog and the README say.
- The RPC password is kept in the desktop secret store (KWallet, Secret Service) when Rivage is built with QtKeychain.
  Otherwise it is in `~/.config/rivage/rivage.conf`, readable by its owner only.
- The Plasma widget keeps its own copy of the connection settings, password included, in Plasma's configuration.
- "Remove and move files to the trash" is refused unless the daemon runs on this computer.
- Rivage sends no telemetry and contacts nothing but the daemon you configure.
