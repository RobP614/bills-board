# Setting up Mom's board (the gift unit)

A checklist for you (the owner). Mom only has to do the WiFi part, and only once.

## 1. Flash it once over USB (at your desk)

1. Plug the charger into the **POWER** USB-C port and your Mac into the **USB** port.
2. From the `firmware/` folder run:
   ```
   pio run -e mom -t upload
   ```
   The `mom` build is the one that follows the **stable** update channel. This is the only time it needs a cable;
   after this it updates itself.
3. If the upload says "No serial data received": hold **BOOT**, tap **RESET**, let go of **BOOT**, run the command again,
   then tap **RESET** afterwards.
4. Open the serial monitor (`pio device monitor`), press `v` and check it says **channel stable**. If it says `beta`, you
   flashed the dev build: run the command above again.
5. Optional but wise: press `S` and check the reset reason is `POWERON` or `EXTERNAL` and "safe mode" is off.
6. Put it in its frame, check the text is upright with the panel power cables at the bottom, and box it up.

## 2. WiFi setup at Mom's house (7 steps for a phone)

The screen shows **JOIN WIFI / BILLS- / BOARD** until the board has a network.

1. Plug in the power (the USB-C port labelled **POWER**).
2. On the phone, open WiFi settings and join **BILLS-BOARD** (there is no password).
3. A setup page should open by itself. If not, open a browser and go to **192.168.4.1**.
4. Tap **Configure WiFi**.
5. Pick Mom's home network from the list. It must be a **2.4 GHz** network (the board cannot use 5 GHz; most routers
   offer both under one name or with "-2G" in the name).
6. Type the WiFi password and tap **Save**.
7. The board restarts by itself after a few seconds: **LOADING**, then the countdown or the clock. Done. It remembers
   the network from now on, even after a power cut.

Wrong password or a new router later: hold the **BOOT** button on the board for **5 seconds**. It forgets the WiFi and
restarts into the JOIN WIFI screen; repeat the steps above. (A board that has never managed to connect also reopens the
setup page by itself after 3 minutes.)

## 3. What she will see

- **Game on:** the live score with quarter and clock, with the down and distance flashing in now and then. A red bar flashes
  "RED ZONE" when the Bills are close to scoring. Touchdown, field goal, safety and turnover animations play once each.
- **Halftime:** the score with HALFTIME.
- **After the game:** the final score with a green W or a grey L and the Bills' record. After a loss it stays for 20
  minutes; after a win for 45 minutes, and the "BILLS WIN!" fireworks play when the game ends and again about 15 and 30
  minutes later. Then the board goes back to its usual screens (the countdown to the next game or the "GO BILLS" clock).
  Unplugging it in between does not replay the fireworks.
- **Game week (kickoff within 3 weeks):** a countdown to the next game ("2 DAYS", and under a day "14:05:33") with the
  opponent, the date, the kickoff time and the TV channel taking turns, alternating with the "GO BILLS" clock.
- **Game day (from 8 AM):** a red GAME DAY bar with the countdown to kickoff.
- **Off-season:** "GO BILLS" and the time.
- **At night** (10 PM to 7 AM) the screen dims. A game that is still going stays bright.
- **BILLS / BOARD (blue and white, nothing moving):** safe mode. The board restarted by itself several times in a short
  while, so it shows this and keeps trying quietly. It goes back to normal by itself after 30 minutes. Unplugging it for
  a few seconds also resets it. If it keeps coming back, check that it is on the 5 V 3 A charger that came with it (a weak charger can make
  it restart) and tell the owner.

## 4. How updates reach her board

- Every night at about 3 AM Eastern the board checks for a new version, downloads it if there is one, and restarts itself.
  She does not have to do anything. It never updates during a game or in the 3 hours before kickoff (unless you push
  an urgent fix, below).
- Mom's board only follows the **stable** channel. A new version reaches it only after **you promote a beta**: push a tag
  of the form `vX.Y.Z` with **no suffix** (for example `v0.4.0`). Tags with a suffix (`v0.4.0-beta.1`) only update your dev
  board.
- If a new version cannot show a picture and load the score within 20 minutes, the board puts the old version back by
  itself.
- **Urgent fix (you only, any time, even mid-game):** tag the fix as usual and wait for the release workflow to finish,
  then flip the update-now switch for that channel:
  `gh workflow run update-now.yml -f channel=stable -f now=true` (or Actions tab -> "Update now (owner)" -> Run workflow;
  or `tools/update_now.sh stable true` locally). Boards check every 5 minutes, so Mom's board shows UPDATING within
  about 8 minutes and restarts. It only installs a version **newer** than the one it runs, gives up on a version after 3
  failed installs, and the 20-minute rollback still applies. Try it on `beta` (your dev board) first. The next tagged
  release clears the switch; to clear it by hand use `now=false`.

## 5. If the screen says NO INTERNET

The board shows this when it has had no internet for 2 minutes. It keeps retrying and goes back to the game by itself.

1. Is the home internet working (can a phone load a web page on the same WiFi)? Restart the router if not and wait a few
   minutes.
2. Is the board plugged into the charger that came with it, in the **POWER** port? Try unplugging it for 10 seconds.
3. Is the router's WiFi name or password new? Hold **BOOT** for 5 seconds and run through section 2 again.
4. Is the board too far from the router? Try it closer; the board only uses 2.4 GHz.
5. Still stuck? Plug a Mac into the **USB** port, run `pio device monitor`, press `s` (status) and `S` (stats), and look at
   the WiFi line and the last poll lines.
