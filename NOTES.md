# Qwen on an A11 framebuffer

The flat ARM64 image runs one text-only Qwen3.5-0.8B chat turn for “Hi how are you”. Entry paints seven horizontal rainbow bands, cleans the framebuffer cache lines, and holds the image for one second using the ARM generic timer. After the display check, the prompt and generated reply appear on white. Input is fixed at build time. The separate console image provides an A11 UART diagnostic prompt.

## Build and run

The build uses Clang with an AArch64 bare-metal target, GNU aarch64-elf binutils, Make, and Python 3 with NumPy and tokenizers. The first build downloads the model and needs about 5 GiB of disk space. QEMU is needed for the framebuffer smoke test.

```sh
make
make host
make smoke
```

The outputs are `build/qwen.bin`, a raw image with the weights embedded, and `build/qwen.elf`, its symbolized counterpart. The host target runs the same C decoder and prints generated tokens. The smoke target runs the raw image in a QEMU ARM64 guest with a memory-backed framebuffer. It checks all seven startup colors, waits for generation to finish, and captures the guest pixels in `build/rainbow.png` and `build/response.png`.

## Model and memory

The packer uses the [official Qwen checkpoint](https://huggingface.co/Qwen/Qwen3.5-0.8B/tree/2fc06364715b967f1860aea9cf38778875588b17). Each matrix row has signed 8-bit weights and one floating-point scale. The image includes the tied embedding/output matrix, all 24 text layers, the output vocabulary, and precomputed rotary positions. The decoder uses greedy sampling with a 128-token budget shared by the chat prompt and reply. The original model license downloads to `build/source/LICENSE`.

The image is about 724.2 MiB. Its contiguous runtime region, including zero-initialized state and stack, is about 746.6 MiB. Framebuffer storage is separate. The ELF symbol `stack_top` gives the exact reservation size for a given build.

## Cable swap and serial diagnostics

`make console` builds `build/console.bin` with no model dependency. The first visible action is the startup rainbow. Immediately after the rainbow the console waits for the first byte on the inherited A11 debug UART. Press Enter in the serial terminal to confirm the connection, or send a command directly. The first byte is preserved. The phone logs connection status, command, and reply on separate lines. When the screen fills, the next line starts on a cleared screen. Use the serial accessory's terminal port at 115200 baud, 8 data bits, no parity, one stop bit. Send `ping` followed by Enter to get `pong`. Send `status` for the implemented transport and model state.

## USB model upload and generation

With the iPhone at the PongoOS shell, use the USB data cable for the whole run. From the project root on the Mac, run:

```sh
make usb-model
python3 tools/upload_usb.py
```

The build uses the PongoOS example SDK and newlib headers from `../PongoOS`. Set `PONGO_DIR` for a different checkout and pass its terminal executable to the uploader with `--pongoterm`. Close any other pongoterm session first.

The uploader loads a shell module, transfers the 29 packed blocks over USB, and checks the phone's acknowledgement after each block. The module verifies size and CRC32 before storing each block in RAM. Rerun the uploader after an interrupted block transfer to resume from the phone's last acknowledgement in the same PongoOS session. After the final block, the module runs the fixed “Hi how are you” prompt once and prints the generated text to the PongoOS console. A reboot discards the model. The standalone UART diagnostic firmware uses a separate boot session.

## Segmented model

Run `make segments` to build `build/segmented.bin` and the block files listed in `build/segments/manifest.json`. This variant splits the embedding at row boundaries, keeps each decoder layer together, and stores the final normalization and token tables in the last block. All 29 blocks fit within 64 MiB each. The packed data still totals 724.2 MiB. The small executable reserves approximately 22.5 MiB for its code, inference state, and stack, in addition to the blocks.

The consumer takes a version-1 `WeightMap` defined in `src/infer.h`. It expects readable, 16-byte-aligned blocks in manifest order, at independently chosen addresses. Each block stays resident for the generation. The decoder checks the count, sizes and CRC32 values before reading weights. The manifest offsets identify positions in the original model byte stream.

Run `make smoke-segments` to compare the contiguous image and the segmented image in QEMU. The test puts blocks in reverse physical order with gaps between them and compares generated token IDs through the stop token. The emulator supplies the blocks before entry. The USB shell module uses the same block layout and decoder.

## Framebuffer entry contract and device status

The assembly entry expects a page-aligned image, an available stack and state region at the offsets given by the linker script, and the 9phone boot-arguments layout in x0. The framebuffer must already be active, addressable, and use 32-bit pixels. The display code uses the supplied byte stride and dimensions. The tested execution environment is EL1 with access to the ARM physical counter and cache-maintenance instructions.

The local PongoOS checkout caps each USB upload at 128 MiB in `src/shell/usbloader.c`. The single packed image exceeds that limit. Physical iPhone X transport, contiguous placement, display color order, and execution remain unverified.

## Standalone streaming chat

With PongoOS running and the DCSD cable connected, use the following from the project root:

```sh
make chat
python3 tools/upload_usb.py --chat
python3 tools/chat.py
```

The uploader stages and checks weights in RAM over USB, attaches their physical memory map to `chat.bin`, and requests a raw boot. The firmware initializes the framebuffer, validates the weights, and waits for the serial client. The Mac uses the pinned tokenizer for user input. The phone runs all inference and sends length-framed token pieces to the Mac as it draws them on the reader display. The client decodes UTF-8 across token boundaries.

The phone retains conversation state across turns and client reconnects. Its 128-token window includes role markers and responses. Each reply can use up to 48 tokens, and the firmware drops the oldest complete turns when it needs space. Use `/new` to clear the conversation. Use `/quit` to leave the client. After each response both displays show output token count and tokens/s measured with the phone's hardware counter. The interval covers decoding and output, excluding prompt processing and history replay.
