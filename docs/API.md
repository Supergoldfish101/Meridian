# API

Use this to connect logging software, scripts or Node-RED. Everything is plain HTTP and WebSocket on port 80 of the controller. There's no encryption, so keep it on your own network.

> A program that sends movement commands turns a real antenna. Test with the motor fuse out first.

## Signing in

Reading status is always allowed. If a PIN is set, everything that changes something needs a token.

```http
POST /api/login
Content-Type: application/json

{"pin":"1234"}
```

The reply is `{"token":"0123456789abcdef"}`. Send it as an `X-Auth` header, or as `?tk=<token>` where you can't set headers.

- A token lasts 24 hours. A restart or a PIN change ends it sooner.
- Only the four most recent tokens stay valid. Reuse yours instead of signing in every time.
- After 10 wrong PINs, sign-in is blocked for one minute and returns `429`.

## HTTP endpoints

| Endpoint | Method | Token | Purpose |
|---|---|---|---|
| `/api/status` | GET | — | Current state |
| `/api/settings` | GET | — | Settings, without passwords or the PIN |
| `/api/settings` | POST | Yes | Change settings. Send only what you want to change. **Stops the motor.** |
| `/api/events` | GET | — | Recent event log, up to 30 entries |
| `/api/login` | POST | — | Get a token |
| `/api/lock` | POST | Yes | `{"locked":true}` or `{"locked":false}`. Needs a PIN to be set. |
| `/api/cal` | POST | Yes | `{"point":"ccw"}` or `{"point":"cw"}`. Captures an end while the motor is stopped. |
| `/api/scan` | GET | Yes | Nearby Wi-Fi networks. Repeat while it returns `{"status":"scanning"}`. |
| `/api/backup` | GET | Yes | All settings, **including the Wi-Fi password and PIN** |
| `/api/restore` | POST | Yes | Restore a backup, then restart |
| `/api/update` | POST | Yes | Install firmware, as a multipart file upload |
| `/api/reboot` | POST | Yes | Restart |
| `/api/factory` | POST | Yes | Erase all settings, then restart |

JSON bodies can be up to 4096 bytes. Common errors are `400` bad request, `401` sign in first, `409` not possible right now, `422` invalid value, `423` update or restart in progress, and `503` busy.

Requests from a web page on another site are refused.

### Status fields

| Field | Meaning |
|---|---|
| `az` | Heading in degrees |
| `tgt` | Target heading, or `null` |
| `trav` | Degrees from the counter-clockwise stop |
| `mov` | `1` clockwise, `-1` counter-clockwise, `0` stopped |
| `st` | `idle`, `move`, `settle` or `fault` |
| `fault` | Fault message, or empty |
| `adc` | Raw sensor reading, 0–4095 |
| `ant` | Selected antenna, `0` for none |
| `aux` | State of relays CH3 to CH6, as `0` or `1` |
| `antPorts` | Output profile: `4`, `2`, or `1` for A/B |
| `locked` | Motor Lock is on |
| `cal.ready` | Both ends are calibrated |
| `rssi`, `ip`, `host`, `up`, `ver`, `reset` | Signal in dBm, address, name, uptime in seconds, firmware version, reason for the last restart |

## WebSocket

Connect to `ws://rotor.local/ws`, or `ws://rotor.local/ws?tk=<token>` if a PIN is set.

**The controller sends:**

| Message | When |
|---|---|
| `{"t":"state", …}` | Four times a second. Same fields as `/api/status`. |
| `{"t":"event","ts":123,"msg":"…"}` | Something was logged |
| `{"t":"auth"}` | Your token is missing or has expired |

**You can send:**

| Message | Effect |
|---|---|
| `{"c":"goto","az":270}` | Turn to a heading |
| `{"c":"stop"}` | Stop. Works even when locked. |
| `{"c":"jog","d":1,"on":true}` | Start turning. `d` is `1` for clockwise, `-1` for counter-clockwise. |
| `{"c":"jog","d":1,"on":false}` | Stop turning |
| `{"c":"park"}` | Go to the park heading, if parking is enabled |
| `{"c":"clear"}` | Clear a fault |
| `{"c":"ant","p":2}` | Select an antenna. `0` turns all off, except in the A/B profile. |
| `{"c":"aux","i":2,"on":true}` | Switch an accessory. `i` is `1` for CH4, `2` for CH5, `3` for CH6. |

- **Repeat the jog message at least once a second** while you want to keep turning. The motor stops if the controller hears nothing for 1.2 seconds. The dashboard and translator repeat it more often than that.
- Commands get no direct reply. Watch the `state` messages to see what happened.
- With `"raw":true`, a jog ignores the position limits. It's meant for calibration only.

## Example

Read the heading with PowerShell:

```powershell
(Invoke-RestMethod http://rotor.local/api/status).az
```
