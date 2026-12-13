# can-bus-lab: an automotive CAN network, simulated on the host

A three-node CAN 2.0B network at 500 kbit/s, with the message set defined once in a DBC file and the C codecs generated from it.

Three nodes on one CAN 2.0A bus at 500 kbit/s, with the roles a car has:

- **ENGINE** publishes `ENGINE_STATUS` (0x100): engine speed, coolant temperature
  and throttle position, the signals an engine ECU puts on the bus.
- **BODY** publishes `BODY_STATUS` (0x200): the four doors, the headlights, the
  turn indicator and the seatbelt.
- **DASHBOARD** receives both, decodes them, runs the warning lamp, and
  publishes `DASHBOARD_STATUS` (0x300) with the lamp state and a fault code.

**Status: host simulation only.** Nothing here has run on a board or in a car.
The bus, the frame timing, the arbitration, the error counters and the three
node firmwares are modelled in C and exercised by a host test suite. There is no
STM32 project, no bxCAN peripheral and no wiring in this repository: the bxCAN
behaviour (filter banks, TEC/REC, error-passive, bus-off, recovery) is
implemented in the node model so it can be tested deterministically.

`make test` runs **172 checks** and they all pass.

## The DBC file is the single source of truth

`dbc/vehicle.dbc` declares the three messages, their identifiers, data lengths,
signal bit positions, scaling and offsets. `tools/dbcgen.py` reads it and
generates `include/dbc_codecs.h` and `src/generated/dbc_codecs.c`, which hold

- the frame identifiers and lengths as macros,
- one struct per message with physical values,
- `dbc_<message>_pack()` and `dbc_<message>_unpack()` built from the DBC bit
  layout, applying the DBC factor and offset in both directions,
- a metadata table of every message and signal as the DBC declares it.

No bit position, scale factor or identifier is written by hand in the firmware.
`make test` starts with `codegen-check`, which regenerates both files from the
DBC and fails if the committed codecs differ by one byte, so the DBC cannot
drift away from the code.

```
$ make codegen
dbc/vehicle.dbc: 3 messages, 12 signals -> include/dbc_codecs.h, src/generated/dbc_codecs.c
```

## What the bus model does

- **Frame timing**: a standard data frame is 47 + 8*DLC bits including the
  intermission, so an 8-byte frame takes 222 us at 500 kbit/s and the
  simulation clock advances by real frame time.
- **Arbitration**: nodes with a pending frame contend, the lowest identifier
  wins, and every loser keeps its frame queued and is counted.
- **Acceptance filters**: bxCAN-style banks in both mask mode
  (`(id & mask) == (filter & mask)`) and identifier list mode. A node with no
  bank receives nothing.
- **Receive FIFO**: three frames deep, like the hardware FIFO.
- **Error counters**: a transmit error adds 8 to TEC, a receive error adds 1 to
  REC, a successful transfer takes one off the matching counter. Error-passive
  at 128, bus-off at TEC 256. A bus-off node transmits nothing and receives
  nothing; it comes back to error-active with both counters cleared after 128
  runs of 11 recessive bits on an idle bus (2816 us at 500 kbit/s).

## The automotive part: a signal that stops arriving

The dashboard timestamps every frame it decodes. If `ENGINE_STATUS` has not
arrived for 100 ms it raises `DASH_FAULT_ENGINE_STALE` and lights the warning
lamp, and the lamp clears as soon as the engine node is heard again. The other
faults are coolant over 110 degC, a door open while the car is moving, and the
seatbelt unbuckled while moving. A door open with the car stationary is not a
fault, which is the behaviour a cluster needs.

## Run it
Use Ubuntu Linux with GCC, GNU Make and Python 3 installed. If needed,
install them with `sudo apt install build-essential python3`. Run these
commands from this `code` folder. No electronics are needed.

```
make test     # codegen drift check, then 172 host checks
make syntax   # -Wall -Wextra -Werror, no warnings
make sim      # a scripted drive printed as a table
make codegen  # regenerate the codecs from dbc/vehicle.dbc
```

`make sim` prints the lamp and the fault reason through a coolant overheat, an
unbuckled seatbelt, an engine node that goes silent and comes back, and a node
driven to bus-off and recovered on the idle bus.

## What the tests prove, and what they do not

Proven on the host:

- The generated codecs put the right bits on the wire for the DBC layout
  (checked against hand-computed byte patterns), apply factor and offset in
  both directions, saturate at the raw maximum, and reject a frame whose length
  disagrees with the DBC.
- The committed codecs are exactly what the DBC generates.
- Arbitration picks the lowest identifier and counts the losers.
- Mask and list filter banks accept and reject the right identifiers.
- TEC/REC reach error-passive at 128 and bus-off at 256, a bus-off node cannot
  send, and it recovers after 128 runs of 11 recessive bits.
- The dashboard decodes both frames, lights the lamp for coolant, door, seatbelt
  and stale-signal faults, clears it when the condition goes away, and publishes
  its own status frame.

Not proven, and not claimed anywhere:

- Anything on hardware. No transceiver, no bxCAN peripheral, no wiring, no
  vehicle, no timing measured on a target.
- Real bus electrical behaviour: bit stuffing is not counted in the frame
  length, and error frames and error counters are driven by injected errors
  rather than by a physical fault.
- Scheduler behaviour: the nodes are ticked by the simulation loop, not by an
  RTOS.

## Layout

```
dbc/vehicle.dbc          the message set, as the DBC declares it
tools/dbcgen.py          DBC parser and C code generator
include/dbc_codecs.h     generated: identifiers, structs, codec prototypes
src/generated/dbc_codecs.c  generated: pack/unpack, metadata tables
include/can.h            frame model and frame timing
include/can_bus.h        bus model: arbitration, delivery, idle time
include/can_node.h       node model: filters, TEC/REC, bus-off, recovery
src/can_bus.c
src/can_node.c
src/engine_node.c        ENGINE node: publishes ENGINE_STATUS every 20 ms
src/body_node.c          BODY node: publishes BODY_STATUS every 100 ms
src/dashboard_node.c     DASHBOARD node: decode, lamp, fault codes, 50 ms
src/sim_main.c           scripted drive, printed as a table
tests/                   host tests: codecs, bus, dashboard
```

## Limits

- Never built, never flashed, never measured. No transceiver, no termination resistor and no real error counter have been touched.
- It is a frame-level bus model with a bit-level arbitration decision: no bit stuffing, no stuff errors, no bus loading.
- The bxCAN register driver for the STM32F103 is not in this repository, so nothing here has run on a chip.
- Bus-off recovery time is computed from the 128 x 11 rule rather than simulated bit by bit.

## Version note

This replaces the first can-bus-lab, whose nodes were a motor node, a sensor
node and a gateway. The bus model, the DBC-driven codecs, the filter banks and
the error counters carry over; the node roles, the message set and the
stale-signal fault logic are new, and the DBC and the generated codecs were
rewritten for the vehicle message set (12 signals across 3 messages).
