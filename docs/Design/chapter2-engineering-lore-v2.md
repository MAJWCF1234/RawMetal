# Chapter 2 Engineering: Lore Draft v2 (recorded 2026-12-01, MJ's paste; draft, not canon)

Direction from MJ: research what makes maximum fear, then match the beats to this lore.

Key points (full text as pasted by MJ is kept in the session transcript):
- Depthworks Engineering kept mine machines running; the mining-robot program (numbered D-units, D4 supervisor, "slightly cursed") was shut down and caged, not scrapped, because scrapping meant reporting why.
- Shift lead Hollis Brandt (new) backdated inspections, echoing Medical's backdated exposure readings. The Investigator (Internal Investigations) sealed Engineering with workers inside; the Ch3 door is sealed on his order. He is heard and seen in traces only (radio, typed memo), never in the flesh.
- Skinbot origin (recommended A): D4 left running in the flooded basement beside the crusher absorbed a worker's remains and skin; resonance keeps what it touches, so it repeats the worker's voice and habits. Rules: follows sound; avoids moving light (lamp room); its skin decays so it keeps taking more (meat).
- Area beats: Upper (control room, foreman office, catwalk ring, hoist house, vent fan house, substation, cable gallery); Ground (big area/Ch3 door with seal tape and weld, lamp room voice loop, locker room peeled worker, robotics hall cages open one more per visit with D4's already open, compressor room, parts store, test bay, vent track); Basement (pump room, meat hall lair, cold store log, crusher and sump with breaker 3 part, service tunnels).
- Notes (signage-safe): foreman desk note, lock-out tag R.T. 14:20, cage tags "UNIT D2", stock sheet overalls 31 (was 38), printer tray sealing order, D4 maintenance log "Unit asked to stop. Request denied.", lamp room loop "Hey, you there?", cold store voice log.
- Prequel hooks: unit numbering, Brandt's backdating, the repeating maintenance-log line.

## Corrections from MJ (2026-12-01)
- The skinbot is a bladed mining robot of a completely different model from the D-series; it is NOT D4. Origin A must be rewritten around that bladed unit.
- D4, the supervisor unit (drone pack model), can be repaired by the player with snap-on parts and then helps in Engineering as an ally. Parts are found across the floors (stock sheet: actuators 0). Built (lab tube `d4-repair`).
- D4 as companion (MJ): he speaks slightly corrupted corporate lines and is vaguely threatening, but he is on your side. Once repaired he follows you, and he can leave Engineering with you unless the skinbot trashes him first. So he is a loss you can suffer: protect him, or lose him (design: he is repairable again at a cost, or gone for good for that run; to decide).
- D4's drive (MJ): if the skinbot wrecks his body you keep his drive in inventory; a spare chassis rebuilds him from scrap later. The drive never says a word (MJ, 2026-12-24). Built: the blast door in the Generator Hall destroys him in front of the player.
- D4 and the generator (MJ): he must help you get the generator working, which opens the Chapter 3 door (state engineering_power on the 189 door; the generator model stands in chunk 181). He does the part you cannot: heavy lifting or a hand-held start while you throw the breakers, so the skinbot hunts both of you during it.

## The way through Chapter 2 (2026-12-24)

Until now the chapter had two endings and you could only reach one: Engineering closed behind you, and its far end was a boarded door. If you went there first you never saw the mine gate, and there was no way back.

- 68 to 109 first. The staff door out of Deep Access Control (108, west) is locked while the mine gate stands open, so nobody walks into Engineering early.
- 109 is the mine gate. It seals. The message says so, the staff door's bolt goes (you hear it, 108), and the objective becomes the way through Engineering.
- 180 to 201: Engineering. The blast door (189) jams. Until it does, the grille is bolted over the duct (203).
- 203, 204: the duct. 202: the old tunnel. Three knocks, the lamps go out behind you, and somebody has lit one on the other side of the boards. That is the end of Chapter 2.

Written by `tools/campaign/chapter2_route.py` (blocks `# ROUTE begin/end` in 108, 109, 189 and 202) and `vent_chase.py` (203). The lab tubes `chapter-play-*` play the whole of it with the player's own keys, in six orders, two of them saving and loading as they go.
