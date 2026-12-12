"""C02 deterministic synthetic replay, one JSON case per line."""
import json
import sys


def replay(case):
    if case["origin"] != "synthetic":
        raise ValueError("this replay only models synthetic Layer boundaries")
    old, cur = case["sources"]
    valid_pair = (all(len(s) == 4 and all(type(x) is int for x in s)
                      and min(s[0], s[2], s[3]) > 0 and s[1] >= 0
                      and s[2] < s[3] for s in (old, cur))
                  and cur[0] == old[0] + 1 and old[3] < cur[2]
                  and old[1] != cur[1])
    session = case["scope"]
    if len(session) != 5 or not all(session) or not valid_pair:
        raise ValueError("invalid session/build/device/epoch/Host-generation or source pair")
    # registration, device, exact swapchain, Layer generation, image, acquire, native frame
    previous = active = bound = ready = admitted_ticket = None
    released = fenced = admitted = submitted = presented = recycled = False
    decision = "unobserved"
    for event in case["events"]:
        kind, *args = event
        if kind == "acquire":
            ticket, source = args
            if (active or len(ticket) != 7 or ticket[1] != session[2]
                    or not all(type(x) is int and x > 0 for x in ticket[:4]+ticket[5:])
                    or type(ticket[4]) is not int or ticket[4] < 0):
                raise ValueError("invalid boundary")
            active, bound = ticket, source
        elif kind == "native_present":
            if args != [active, bound] or active is None:
                raise ValueError("unmatched native Present")
            if bound == old:
                previous = active
            active = bound = None
        elif kind == "clone_ready":
            # exact pair, converter slot/incarnation, clone ID and observed copy fence
            if args != [case["sources"], *case["owner"]]:
                raise ValueError("copy completion belongs to another owner")
            if ready or len(case["owner"]) != 4 or case["owner"][0] < 0 or min(case["owner"][1:]) <= 0:
                raise ValueError("invalid or repeated clone")
            ready = case["owner"]
        elif kind == "decide":
            ticket, scene = args
            if decision != "unobserved":
                raise ValueError("duplicate decision")
            if not active:
                decision = "closed_window"
            elif ticket != active or bound != cur or not previous or previous[:4] != active[:4]:
                decision = "identity_conflict"
            elif previous[5] >= active[5] or previous[6] + 1 != active[6]:
                decision = "native_frame_discontinuity"
            elif not ready:
                decision = "clone_not_ready"
            elif scene != case["sources"]:
                decision = "scene_mismatch"
            else:
                admitted_ticket = tuple(active)
                admitted = True
                decision = "admitted"
        elif kind == "submit":
            if not admitted or submitted or args != [active, ready] or not active or tuple(active) != admitted_ticket:
                raise ValueError("unauthorized submit")
            submitted = True
        elif kind == "generated_present":
            if not submitted or presented or not active or tuple(active) != admitted_ticket or args != [active, ready]:
                raise ValueError("unmatched generated Present")
            presented = True
        elif kind in ("release", "last_gpu_read"):
            if not submitted or args != [ready]:
                raise ValueError("foreign clone completion")
            if kind == "release":
                if released: raise ValueError("duplicate release")
                released = True
            else:
                if fenced: raise ValueError("duplicate final fence")
                fenced = True
        elif kind == "reclaim":
            if args != [ready] or not ready or recycled:
                raise ValueError("invalid reclaim")
            recycled = (released and fenced) if admitted else decision != "unobserved"
        else:
            raise ValueError(kind)
    return [decision, submitted, presented, released, fenced, recycled]


if __name__ == "__main__":
    with open(sys.argv[1], encoding="utf-8") as stream:
        for line in stream:
            case = json.loads(line)
            outcome = replay(case)
            if outcome != case["expected"]:
                raise SystemExit(f"{case['name']}: {outcome} != {case['expected']}")
            print(json.dumps([case["name"], *outcome]))
