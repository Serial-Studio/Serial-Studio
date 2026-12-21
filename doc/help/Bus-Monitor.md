# Bus monitor (Pro)

Your PLC polls three drives over RS-485 and one of them drops out a few times an hour. All you see on the dashboard is a gap, with no hint of why. The bus monitor lists every message on the line with its time. Put it in Modbus RTU mode and it also tells you which request went unanswered, which reply failed its CRC and which slave answered with an exception.

## Overview

The bus monitor is a panel in the console, and it has two modes:

| Mode | What it shows |
|------|---------------|
| **Messages** | Every send and every received burst of bytes, with its time, direction and length |
| **Modbus RTU** | Every Modbus RTU frame on the line, labelled master or slave, with request and response paired and faults diagnosed |

The bus monitor is a Serial Studio Pro feature. Its **Bus Monitor** button appears in the console toolbar when a license or the trial is active. See [Pro vs Free](Pro-vs-Free.md).

You don't need a project for it. It works in Console Only, Quick Plot and Project File mode, on any connection the console shows, and it only reads: nothing it does transmits. If you have several devices connected, it follows whichever one is selected in the console.

The monitor records only while its panel is open. Anything that passes while the panel is closed isn't kept, so when you reopen the panel the buffers start out empty.

## Quick start: watch a Modbus RTU line

1. Wire a USB to RS-485 adapter in parallel with the bus (A to A, B to B, common to common). The adapter only listens.
2. In the **Setup** panel choose **UART**, pick the adapter's port and set the baud rate, parity and stop bits of the bus. Select **Console Only (No Parsing)** and click **Connect**. Don't use the Modbus driver here, because it's a master and would poll the line itself.
3. Click **Bus Monitor** in the console toolbar. If the toolbar is narrow, the button sits under **Utilities**.
4. Set the mode to **Modbus RTU**.

Rows show up as the master polls. When an exchange is healthy you get two of them:

| Time | Role | Slave | Function | Length | Data Summary | CRC | Diagnosis |
|------|------|-------|----------|--------|--------------|-----|-----------|
| 10:06:13.413 | Master | 1 | Read Holding Registers | 8 | Start address 0x0010, Quantity 2 | OK | |
| 10:06:13.431 | Slave | 1 | Read Holding Registers | 9 | U16: [10, 20] | OK | |

Unplug the slave and the master's row turns red: `Slave 1 did not respond`.

## Controls

| Control | Mode | What it does |
|---------|------|--------------|
| Mode | both | Switches between **Messages** and **Modbus RTU**. Rows already listed stay; buffered bytes and request pairing start over |
| **Pause** / **Resume** | both | While paused, incoming data is discarded and not counted. Resuming starts from clean buffers |
| **Clear** | both | Empties the table, the timeline and the counters |
| **Response timeout** | Modbus RTU | How long a request waits for its response: 10 to 10,000 ms, default 500 ms |
| **Quiet time** | Messages | Idle time that ends a received message: 1 to 1000 ms, default 10 ms |
| **Issues only** | Modbus RTU | Keeps only the rows with a warning or an error |
| **U16**, **S16**, **U32**, **S32**, **F32**, **BIN** | Modbus RTU | Formats used to show register values in the Data Summary. Tick several to see them side by side |

To the right of the controls, a line counts the messages, errors and warnings since the last clear and shows the average interval between the listed messages. The counts don't go down when old rows are removed.

Only the most recent 5000 messages are kept. The monitor's settings are saved with the application.

## Table

| Column | Meaning |
|--------|---------|
| Time | When the message completed, to the millisecond |
| Role, or Direction | **Master**, **Slave** or **Unknown** in Modbus RTU mode; **TX** or **RX** in Messages mode |
| Slave | The slave address. `-` for bytes that did not verify as a frame |
| Function | The function name, such as Read Holding Registers. An exception names the function it refuses |
| Length | Bytes in the whole frame, address and CRC included |
| Data Summary | What a request asks for, or the values a response carries |
| CRC | **OK**, or **Failed** for bytes that never verified |
| Diagnosis | Every finding on the row, separated by semicolons |
| Raw Frame | The bytes in hexadecimal |

A row with an error is tinted red. If the worst finding on a row is a warning, the row is yellow. The table follows the newest row until you scroll up, then picks up again once you scroll back to the end. Messages mode hides the Modbus columns.

The 32-bit formats in the Data Summary read two registers per value, high word first, which means an odd last register isn't shown. If you tick no format at all, you get the registers in hexadecimal. Coils are listed as bits, lowest bit of each byte first.

## Diagnoses

Errors, shown in red:

| Diagnosis | Meaning |
|-----------|---------|
| CRC check failed | Bytes that match no frame with a valid CRC. They are listed as one row |
| Incomplete frame | Bytes still unframed after the line stayed idle for 100 ms |
| Slave N did not respond | No response within the timeout, or the master sent its next request first |
| Response does not match the request | The response came from another slave or answers another function |
| Write response differs from the request | A write was echoed with another address, value or quantity |
| Byte count does not match the quantity | A read returned more or fewer bytes than were asked for |
| Undefined exception code | An exception reply with a code the protocol does not define |
| Request parameters are out of range | An address above 247, a read sent to the broadcast address, or a quantity, value or byte count outside the protocol's limits |

Warnings, shown in yellow:

| Diagnosis | Meaning |
|-----------|---------|
| Late response | A response that arrived after its request had timed out |
| Response without a request | A response with no request before it. Common for the first row after the panel opens |
| Slave reported an exception | An exception reply with a standard code, named in the Data Summary |
| Unknown or custom function code | A function the monitor has no length rule for |

Information, not tinted: **Broadcast write, no response expected** for a write to address 0.

A silent slave doesn't add rows, because the no-response diagnosis goes on the request's own row. You'll see it once the timeout passes, even if nothing else is sent.

## Timeline

On the **Timeline** tab the same messages are drawn as bars on a time axis, with requests and sends in the upper lane and responses and received messages in the lower one. Each bar takes the color of its severity.

- The window is 5 seconds by default. **Zoom In** and **Zoom Out** halve and double it, between 200 ms and 10 minutes. The mouse wheel does the same.
- The right edge follows the newest message.
- Hover a bar to see its time, role, length, bytes and diagnosis.

When a slave answers late, the gap between a bar in the upper lane and the one below it gets wider. A slave that stops answering leaves red bars in the upper lane with nothing under them.

## How frames are found

Silence is what separates Modbus RTU frames on the wire. A serial adapter hands over bytes in chunks that don't preserve those silences, so the monitor doesn't rely on them. What it does is read the function code, work out the lengths a request or a response with that function can have, and accept the one whose CRC verifies. When bytes verify as nothing, it moves forward one byte at a time until frames verify again, and it lists the skipped bytes as one failed row.

The function and the length tell the monitor whether a frame is a request or a response. Sometimes the two look alike (a write echo, or a coil response of the same size as its request). In that case a request that is waiting for an answer from the same slave decides.

## Limits

- Modbus RTU only. Modbus TCP and Modbus ASCII aren't decoded.
- A frame gets the time of the chunk it completed in. Two frames delivered in one chunk share a time, so interval readings are as fine as the adapter's buffering, usually 1 to 16 ms. Lower the adapter's latency timer if you need finer readings.
- A custom function code is listed as a frame only when it arrives as a chunk of its own.
- If a master repeats a write before the slave answers, the repeat can be read as the echo of the first one.
- After a damaged frame, up to a few hundred bytes can be listed a moment late while the monitor finds the next valid frame.
- The monitor doesn't turn sniffed registers into dashboard values. To plot them, read them with the [Modbus driver](Drivers-Modbus.md).

## See also

- [Modbus Driver](Drivers-Modbus.md): poll a device as a Modbus master and plot its registers.
- [Console Annotations](Console-Annotations.md): label byte ranges of any protocol with a decoder script.
- [Console Automation](Console-Automation.md): command lists, auto-reply rules and color rules.
- [UART / Serial Driver](Drivers-UART.md): serial port settings and the control-line indicators.
- [Toolbar & Button Reference](Toolbar-Reference.md): every console toolbar button.
