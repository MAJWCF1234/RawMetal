"""What the hole check found in Chapter 1, closed. Safe to run again."""
import glob, os, re
HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(HERE, "..", "..", "src", "assets", "campaigns", "maps")
END = "--- CUSTOM_CAMPAIGN_DATA_END"
MARK, STOP = "# CHAPTER 1 CLOSE", "# CHAPTER 1 CLOSE end"
OFFICES = ["VISIBLE_GROUP|0|3"]      # the office hall behind the warehouse's upper windows
WORK = {
    16: OFFICES, 17: OFFICES, 18: OFFICES, 19: OFFICES,
    # A strip of daylight over the shutter, one finger wide.
    25: ["STRUCT|0|10.5|0.16|13.5|0.28|-22.6|-22.48|0|12"],
    # The track bed ran on under the checkpoint door and out of the world.
    62: ["STRUCT|0|10|0|14|0.3|-20|-19.22|0|15"],
    # What the last man in the aid station is lying on. The bed's own box is as tall as its headboard, and it had him
    # up in the air on it, talking to people.
    56: ["STRUCT|0|17.72|5.9|19.48|6.7|-18.7|-18.585|0|21"],
}
SWAP = {
    56: [("FIXTURE|0|234|18.6|6.3|0|1.98|0.94|0.84|3.1415927|1", "FIXTURE|0|234|18.6|6.3|0|1.98|0.94|0.84|3.1415927|0"),
         ("|17.85|6.3|-18.42|-1.5707964|4|", "|18.4|6.3|-18.55|-1.5707964|4|")],
}
for room, lines in WORK.items():
    path = glob.glob(os.path.join(MAPS, f"{room:03d} *.rmc"))[0]
    text = open(path, encoding="utf8", newline="").read()
    nl = "\r\n" if "\r\n" in text else "\n"
    text = re.sub(re.escape(MARK) + r"\r?\n.*?" + re.escape(STOP) + r"\r?\n", "", text, flags=re.S)
    for old, new in SWAP.get(room, []):
        assert old in text or new in text, (room, old)
        text = text.replace(old, new)
    at = text.index(END)
    text = text[:at] + nl.join([MARK, *lines, STOP]) + nl + text[at:]
    open(path, "w", encoding="utf8", newline="").write(text)
    print(room, len(lines))
