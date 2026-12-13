"""Compare matching engine P6 captures. Fail on any scene channel over --tolerance."""
import argparse
from pathlib import Path
import sys


def load_frame(path):
    with path.open("rb") as frame:
        if frame.readline() != b"P6\n":
            raise ValueError(f"{path} is not an engine P6 frame")
        width, height = map(int, frame.readline().split())
        if min(width, height) < 1 or frame.readline() != b"255\n":
            raise ValueError(f"invalid dimensions or color depth in {path}")
        rgb = frame.read()
        if len(rgb) != width * height * 3:
            raise ValueError(f"incorrect byte count in {path}")
        return (width, height), rgb


def compare(before, after, tolerance, live_timer):
    size, a = load_frame(before)
    other, b = load_frame(after)
    if size != other:
        raise ValueError(f"{before} is {size}, {after} is {other}")
    # The HUD is exactly tripled in the native 1080p swapchain capture.
    # Reject other sizes instead of guessing the letterbox or scale.
    scale = {(640, 360): 1, (1920, 1080): 3}.get(size)
    if live_timer and scale is None:
        raise ValueError("--live-timer requires a 640x360 or 1920x1080 room capture")
    changed = timer = over = peak = timer_peak = 0
    ink = bytes((225, 200, 130))
    if a != b:
        for i in range(0, len(a), 3):
            if a[i:i+3] == b[i:i+3]:
                continue
            delta = max(abs(a[j] - b[j]) for j in range(i, i+3))
            changed += 1
            if live_timer:
                y, x = divmod(i // 3, size[0])
                # A three-digit FPS next to a two-digit duration extends
                # the last glyph through column 174. Only HUD ink counts.
                if (10 * scale <= x < 175 * scale and 310 * scale <= y < 315 * scale
                        and (a[i:i+3] == ink or b[i:i+3] == ink)):
                    timer += 1
                    timer_peak = max(timer_peak, delta)
                    continue
            peak = max(peak, delta)
            over += delta > tolerance
    print(f"{before.name} -> {after.name}  {size[0]}x{size[1]}  "
          f"changed={changed}  timer={timer}  timer_peak={timer_peak}  "
          f"scene_peak={peak}  over_tolerance={over}")
    return over == 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path, help="control PPM file or folder")
    parser.add_argument("after", type=Path, help="candidate PPM file or folder")
    parser.add_argument("--pattern", default="*.ppm", help="filename glob for folder comparisons")
    parser.add_argument("--tolerance", type=int, default=0, help="maximum absolute channel error (default 0)")
    parser.add_argument("--live-timer", action="store_true",
                        help="report live performance text separately at 640x360 or 1920x1080")
    args = parser.parse_args()
    if not 0 <= args.tolerance <= 255:
        parser.error("tolerance must be between 0 and 255")
    a, b = args.before, args.after
    if a.is_dir() and b.is_dir():
        left = {f.relative_to(a) for f in a.glob(args.pattern) if f.is_file()}
        right = {f.relative_to(b) for f in b.glob(args.pattern) if f.is_file()}
        if not left or left != right:
            parser.error(f"need the same nonempty frame set, unmatched files {sorted(left ^ right)}")
        pairs = [(a / name, b / name) for name in sorted(left)]
    elif a.is_file() and b.is_file():
        pairs = [(a, b)]
    else:
        parser.error("provide two existing files or two existing folders")
    try:
        outcomes = [compare(old, new, args.tolerance, args.live_timer) for old, new in pairs]
    except (ValueError, OSError) as error:
        parser.error(str(error))
    return 0 if all(outcomes) else 1


if __name__ == "__main__":
    sys.exit(main())
