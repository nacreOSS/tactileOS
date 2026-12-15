# Hello Keyboard Applet

The Hello Keyboard applet exposes a BLE HID keyboard named **tactileOS Keyboard** and accepts delayed typing requests through the UART AT interface. It requires no external wiring.

## Select and pair

1. Run `idf.py menuconfig`.
2. Select **tactileOS → Startup applet → Hello keyboard**.
3. Build and flash the firmware.
4. Pair the computer or phone with `tactileOS Keyboard`.
5. Wait for the BLE link to be authenticated before sending text.

## Type text

```text
AT+TYPE=<delay_ms>[,<text>]
```

Examples:

```text
AT+TYPE=1000,Hello from tactileOS
AT+TYPE=5000
```

The delay is in milliseconds. If text is omitted, the applet types `Hello World`. Text is sent as USB-style keyboard usages over BLE after the delay. Each keystroke includes a press and release report with a short interval between reports.

The maximum text length is 127 bytes. Only characters mapped by the applet's US keyboard layout are supported; unsupported characters are skipped and logged. Newlines, tabs, Unicode, and arbitrary keyboard layouts are not translated. Shift is applied for uppercase letters and supported symbols.

## Responses and errors

- `OK`: a typing task was scheduled.
- `BLE_NOT_AUTHENTICATED`: pair/authenticate before requesting typing.
- `TYPE_ALREADY_PENDING`: one request is already waiting or typing.
- `INVALID_TYPE_ARGUMENTS`: malformed delay or argument separator.
- `TYPE_TEXT_TOO_LONG_OR_TASK_FAILED`: text exceeded the limit or the task could not be created.

Only one typing request can run at a time. Disconnecting the BLE host stops the task; reconnect and authenticate before sending another request.
