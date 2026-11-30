# Display function map

Static analysis of the stock ESP32-C3 firmware. Proposed labels describe behavior. Ghidra labels are unchanged. Signatures describe observed arguments and omit unresolved types. A decompiler may drop forwarded registers on thunks and tail calls.

| Runtime address | App offset | Original label | Proposed label | Observed signature | Callers, callees or evidence | Confidence |
|---|---|---|---|---|---|---|
| `0x403807e4` | `0x3d7d8` | `FUN_ram_403807e4` | application entry | `startup()` | Image entry; initializes machine state and transfers control. | High |
| `0x420024ee` | `0x424ee` | `FUN_ram_420024ee` | construct display | `(display*)` | Calls 420155fc with CS=10, DC=6, RESET=7, BUSY=8 in a1–a4. | High |
| `0x420025ca` | `0x425ca` | `FUN_ram_420025ca` | configure display | `(display*)` | 42007d92 → this → 420137ea and 420152fe. | High |
| `0x42003658` | `0x43658` | `FUN_ram_42003658` | render weather | `(display*, …)` | Weather string xrefs at 42003754 and 42003988; calls 420031de. | High |
| `0x42003482` | `0x43482` | `FUN_ram_42003482` | render stored photo | `(display*, path) → int` | Checks 30,000 bytes, reads 100-byte rows, calls 4200223e and 420031de. | High |
| `0x4200223e` | `0x4223e` | `FUN_ram_4200223e` | draw packed row | `(display*, x, y, bytes, width)` | Decodes indices via 3c11df6c and calls 420004b6. | High |
| `0x420004b6` | `0x404b6` | `FUN_ram_420004b6` | plot packed pixel | `(display*, x, y, rgb565)` | Calls 42000402; writes two bits at a time at framebuffer +0x6c. | High |
| `0x42000402` | `0x40402` | `FUN_ram_42000402` | RGB565 to index | `(rgb565) → index` | Maps black, white, yellow and red to 0 through 3. | High |
| `0x42000616` | `0x40616` | `FUN_ram_42000616` | fill packed framebuffer | `(display*, rgb565)` | Fills 30,000 bytes with palette index × 0x55. | High |
| `0x420031b2` | `0x431b2` | `FUN_ram_420031b2` | begin render pass | `(display*) → panel*` | Clears page state and invokes virtual fill. | High |
| `0x420031de` | `0x431de` | `FUN_ram_420031de` | send page and finish refresh | `(display*) → bool` | Calls 4201603e, then 4201574a and 420158b0 for full screen. | High |
| `0x420155fc` | `0x555fc` | `FUN_ram_420155fc` | construct HX8717-like panel driver | `(panel*, cs, dc, rst, busy)` | Calls 420151cc with 400×300, active-low BUSY, timeout 50,000,000. | High |
| `0x420151cc` | `0x551cc` | `FUN_ram_420151cc` | construct panel base | `(panel*, pins, status, timeout, …)` | Stores pin fields, 4 MHz, and packed SPI settings 0x0001. | High |
| `0x420137ea` | `0x537ea` | `FUN_ram_420137ea` | SPI begin | `(spi*, sck, miso, mosi, ss) → bool` | 420025ca supplies (4,-1,5,10). Already-started path returns success. | High |
| `0x4201c7dc` | `0x5c7dc` | `FUN_ram_4201c7dc` | digitalWrite equivalent | `(pin, level)` | Used for RESET, CS, DC and GPIO3; delegates to 4202212c for regular GPIO. | High |
| `0x4201c82e` | `0x5c82e` | `FUN_ram_4201c82e` | digitalRead equivalent | `(pin) → level` | BUSY poll delegates to 420221b4 for regular GPIO. | High |
| `0x42013942` | `0x53942` | `FUN_ram_42013942` | SPI begin transaction | `(spi*, hz, packed_settings)` | Locks, resolves divider, calls 4201f154 to configure SPI registers. | High |
| `0x420139a4` | `0x539a4` | `FUN_ram_420139a4` | SPI end transaction | `(spi*)` | Called by standalone command/data and end-stream helpers. | High |
| `0x420139d4` | `0x539d4` | `FUN_ram_420139d4` | SPI transfer byte | `(spi*, byte)` | Dispatches to transfer routine according to transaction state. | High |
| `0x420152fe` | `0x552fe` | `FUN_ram_420152fe` | initialize panel GPIO and state | `(panel*, diagnostic_baud, initial, reset_ms, pulldown)` | 420025ca passes (0,1,2,0); invokes base reset 42015258. | High |
| `0x42015258` | `0x55258` | `FUN_ram_42015258` | base hardware reset | `(panel*)` | Push-pull or release variant selected by reset pulldown flag. | High |
| `0x420153fe` | `0x553fe` | `FUN_ram_420153fe` | wait while BUSY | `(panel*, diagnostics, fallback_ms)` | Polls configured active level and applies elapsed-time cutoff. | High |
| `0x420154d8` | `0x554d8` | `FUN_ram_420154d8` | write command | `(panel*, byte)` | DC low, software CS low, transfer, CS high, DC high. | High |
| `0x4201554c` | `0x5554c` | `FUN_ram_4201554c` | write data byte | `(panel*, byte)` | One SPI transaction and CS pulse for each byte. | High |
| `0x4201559c` | `0x5559c` | `FUN_ram_4201559c` | begin data stream | `(panel*)` | Starts transaction and asserts CS. | High |
| `0x420155ce` | `0x555ce` | `FUN_ram_420155ce` | stream byte | `(panel*, byte)` | Disassembly preserves a1 in tail jump to SPI transfer. | High |
| `0x420155d4` | `0x555d4` | `FUN_ram_420155d4` | end data stream | `(panel*)` | Deasserts CS and ends transaction. | High |
| `0x420156a2` | `0x556a2` | `FUN_ram_420156a2` | set RAM window | `(panel*, x, y, w, h, flag)` | Sends 0x83 with inclusive big-endian coordinates. | High |
| `0x4201603e` | `0x5603e` | `FUN_ram_4201603e` | write native packed image | `(panel*, bytes, unused, x, y, w, h, invert, mirror_y, pgm)` | 0x10 and packed buffer after window setup; full renderer passes false flags. | High |
| `0x42015b0a` | `0x55b0a` | `FUN_ram_42015b0a` | initialize panel RAM fill | `(panel*, value)` | 0x10 then 30,000 bytes, 0x55 for 0xff input, otherwise 0x00. | High |
| `0x420158e8` | `0x558e8` | `FUN_ram_420158e8` | panel register initialization | `(panel*)` | Conditional reset; 15 register writes; calls 42015842. | High |
| `0x42015842` | `0x55842` | `FUN_ram_42015842` | panel power on | `(panel*)` | If off, 0x04 plus BUSY wait. | High |
| `0x42015640` | `0x55640` | `FUN_ram_42015640` | trigger refresh | `(panel*, partial)` | 0x50 then 0x12; ends by clearing initialized flag. | High |
| `0x4201574a` | `0x5574a` | `FUN_ram_4201574a` | refresh whole window | `(panel*, partial)` | 0x83 window of 400×300 with flag 1, then forwards refresh flag. | High |
| `0x42015778` | `0x55778` | `FUN_ram_42015778` | refresh clipped rectangle | `(panel*, x, y, w, h)` | Clips and aligns to four pixels; selects window and refresh flags. | High |
| `0x42015876` | `0x55876` | `FUN_ram_42015876` | panel power off | `(panel*)` | If powered, 0x02/00 and BUSY wait. | High |
| `0x420158b4` | `0x558b4` | `FUN_ram_420158b4` | panel hibernate | `(panel*)` | Power off; 0x07/A5 when reset pin exists. | High |
| `0x42007ce0` | `0x47ce0` | `FUN_ram_42007ce0` | application sleep path | `(interval_low, interval_high)` | Called from 42007d92; hibernates panel before GPIO3 low and sleep calls. | High |

Reproduce the display trace with the XREF from `0x3c10036c` to `0x42003754` inside the weather renderer. Follow `0x420031de` to `0x4201603e` for transfer and `0x4201574a` for refresh. The panel vtable at `0x3c11fa0c` (app offset `0x1fa0c`) includes base init at +4, full refresh at +0x38, power-off thunk at +0x40 and hibernate at +0x44.
