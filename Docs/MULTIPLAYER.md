# Playing co-op

One player hosts on their own computer. Up to three friends join. Everyone needs the same build of the game.

## Host
1. Title screen: **CO-OP**, then **HOST A GAME**.
2. Give friends the address under **FRIENDS JOIN AT** (the **COPY** button copies it).
3. Pick a champion. **START** unlocks when every guest is ready. Friends can also join after the start.

## Join
1. Title screen: **CO-OP**.
2. Same network: pick the game under **GAMES NEARBY**. Otherwise type or paste the host's address and press **JOIN**.
3. Pick a champion and press **READY**. During a run, press **JOIN RUN** to drop in beside a teammate.

## Over the internet
The lobby shows local addresses only. Use one of these:
- **VPN such as Tailscale:** everyone joins the same VPN and uses the host's VPN address with `:7777`.
- **Port forwarding:** the host forwards **UDP 7777** to their computer in the router and shares their public address.

Allow the game through the host's firewall: **UDP 7777** to play, **UDP 47777** for GAMES NEARBY. If 7777 is taken, the game uses the next free port, and the lobby shows the one in use.

## In a run
- Enemies, bosses, chests, large chests and shrines grow with the party. A boss drops one relic for each player, a shrine always drops one. Tune them in `[Party]` in `Config/Balance/Progression.ini`.
- Everyone is paid from every gold drop. Relics go to whoever picks them up.
- When you fall, you watch teammates (attack buttons switch) until one revives you at your totem.
- Opening a rift starts a countdown for the whole party: 5 seconds to a boss, 8 to Duck Haven.
- In Duck Haven everyone has their own Duck Power, altar uses and race, and a bought relic stays on sale for the others. The next stage starts once every player has used the rift there. Friends who join during a visit arrive in the garden.
- A merchant's cart in a stage sells one of its relics, to whoever pays first. Then it closes for everyone.
- Only the host can start, restart or return the party to the lobby. If the host quits, the run ends for everyone.

## Try it on one computer
Run this twice from the project folder. Host in one window and join from the other:

    ~/UnrealEngine/5.9.0/Engine/Binaries/Linux/UnrealEditor "$PWD/Duck.uproject" -game -windowed -ResX=1280 -ResY=720
