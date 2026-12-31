# Playing Co-op

1 host + up to 3 friends; same build required.

| Role | Flow |
|---|---|
| **Host** | **CO-OP** -> **HOST A GAME** -> share **FRIENDS JOIN AT** (**COPY**) -> pick champion -> **START** (unlocks when all guests ready; late join OK). |
| **Join** | **CO-OP** -> **GAMES NEARBY** (LAN) or paste address + **JOIN** -> pick champion -> **READY** (mid-run: **JOIN RUN** spawns by teammate). |

## Internet & Ports
Lobby shows local IPs only:
- **VPN (e.g. Tailscale):** connect via `<VPN-IP>:7777`.
- **Port forward:** forward **UDP 7777** to host, share public IP.
- **Host firewall:** allow **UDP 7777** (gameplay; auto-shifts to next free port shown in lobby if taken) and **UDP 47777** (**GAMES NEARBY**).

## Run Rules
- **Scaling & loot (`[Party]` in `Config/Balance/Progression.ini`):** enemies, bosses, chests, large chests, shrines scale with party. Boss drops 1 relic/player; shrine always drops 1. Gold pays all; relics go to picker.
- **Downed & rifts:** spectate teammates (attack switches) until totem revive. Two kinds: a small one where a teammate fell (costs gold), and one **totem pole per stage** (`ADuckTotemPole`, `ADuckGameMode::PlaceTotemPole`, parties only, random spot): free, once, brings back everyone who is down. Both work **only between battles** (`ADuckReviveTotem::bInBattle`): not in the boss fight, not while an enemy hunts within `EnemyForgetDistance` (50 m), and 3 s after the last one. Haven and the next stage revive everyone; the **boss rift does not** (`CarryFallen`: the fallen and their small totem come along and can be helped up after the boss). Rift countdowns: **5s** boss, **8s** Duck Haven.
- **Haven & carts:** Duck Power, altar, race are per-player; bought Haven relics stay on sale for others; next stage waits for all at Haven rift; late joiners land in garden. Stage carts sell 1 relic to first buyer, then close for all.
- **Host:** sole start/restart/lobby control; host quit ends run.

## Local Test (run twice from repo root)
```bash
~/UnrealEngine/5.9.0/Engine/Binaries/Linux/UnrealEditor "$PWD/Duck.uproject" -game -windowed -ResX=1280 -ResY=720
```
