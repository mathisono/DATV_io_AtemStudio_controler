# W6CX Revision N • bring-up checklist

Use the Waveshare ESP32-S3-POE-ETH-8DI-8DO, W5500 and 16 MB flash. Use the built-in Ethernet profile on the station LAN. Back up the original flash and settings first. The commissioning team should keep the RF path isolated, disconnect the transmitter PTT lead and check continuity at J7. Do not rely on a web status indicator for electrical isolation.

## Controller

1. Follow sheets 02–04. Leave input COM, IN2 and IN7 open. Return the dry contacts to DI DGND. Repurpose the maintained switch. Connect SW1 between IN8 and DI DGND. Do not apply voltage to this contact.
2. For local commissioning, connect a private USB console at 115200 baud and type a question mark. It prints the Ethernet IP, web credentials and PC2 ready key. The device generates a separate 64-character lowercase hexadecimal key in nonvolatile storage. Do not record or share the console transcript.
3. In Setup, verify the ATEM address, the contact polarities and the six-source profile. Choose Apply profile once if needed. Existing M desk settings use the same schema. A blank or incompatible setup must be commissioned. Recheck the assigned PC1 and RX1 key fills, MP1 artwork, untied DSK 1, KEY 4 content and the Multi View SDI cable to input 7.
4. With OUT1 disarmed, verify that reboot requests Auto even if the last operator chose Manual. Auto pending waits for switcher feedback. Test both switch positions at boot. Each should give Auto after feedback checks. Move the maintained switch to closed for Auto or open for Manual. Verify 50 ms debounce. From Manual, choose Select Auto on the web desk and confirm that the open switch does not override the web command. Close SW1 and then open it to reselect Manual. The current mode and the switch position are displayed separately. A stale browser request should prompt a state refresh.
5. Selecting Manual cancels a pending start, stops automation and requests OUT1 release. It leaves the current picture for the operator. A fault may also stop Auto. Check physical release at J7. Use Select Auto to resume video only. To enable station PTT after electrical checks, enter Manual, clear active locks, then use Arm PTT with verified output polarity and independent cutoff. That action enters Auto and arms OUT1. The 120-second timer covers idle time only.

## PC1 on Raspberry Pi 4

In Diablo select Transmitter → PTT action → LockAlert · GPIO (PC1). BCM 17, physical pin 11 and High match the proposed buffered driver in sheet 10. Check for conflicts and default-off bias. The Pi drives a compatible logic input with pin 6 as driver return. Only isolated K3 contacts reach IN1 and DI DGND. Never connect the coil directly to the Pi. The GPIO Zero Python package and service-account access to that pin are required. Test release on software stop, process loss and restart. Use a separate hardware timeout if a stuck logic output must release the contact.

## PC2 on the Intel host

**LockAlert TCP — Intel PC → Ethernet → PC2, with DekTec SDI selected.**

DekTec SDI output is planned for a future Diablo version. The current DekTec ASI profile feeds the modulator and does not enable PC2. The Waveshare endpoint and desk simulation remain available for testing. Confirm that choosing ASI cannot assert PC2, even with an old saved TCP setting.

When SDI output is supported, select DekTec SDI in Diablo and verify the picture on ATEM SDI 2. Under Transmitter choose LockAlert · TCP (PC2), enter U1's wired IPv4 address, TCP port 80 and the PC2 ready key. The SDI 7 Multi View return is independent.

The worker sends HTTP POST /api/pc2-ready over TCP with X-W6CX-Ready, text/plain and the exact lowercase body on or off. Use one sender and an isolated, trusted LAN. HTTP exposes the key to anyone able to read that traffic. Do not forward this endpoint to a public network. A 200 response must echo the body. A 403 indicates a key problem. A 409 requires a running Auto session started by PC1 or RX1. Start that session and press PTT again. No queued activation follows a refusal.

Accepted means U1 acknowledged the signal. Check the qualified PC2 indicator and ATEM Program and Preview separately. An on acknowledgement is followed by a 0.9 s wait before renewal. E-Stop / PTT Off requests off. If renewals stop, U1 clears the lease 3 s after the last accepted pulse, then applies the 50 ms input filter. Test both deliberate release and cable removal. Test loss of only the PC2 network link so that ATEM Ethernet control remains available. A stale browser alone does not cancel the host service.

PC2 and RX2–4 can join and sustain an existing session. Only a sole RX1 or PC1 may start a new one. Use sheet 09 to record observed results and sheet 11 for Remote PTT. No signal-only action starts local RF or media playback. Where station PTT is independently armed, an eligible source can cause the controller to request transmission.
