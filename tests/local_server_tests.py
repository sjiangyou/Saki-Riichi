#!/usr/bin/env python3
"""Exercise four localhost seats against the real C++ match controller."""

import http.client
import json
import re
import subprocess
import sys
import tempfile
import time
import urllib.parse
from pathlib import Path


def main(server_path):
    web_root = tempfile.TemporaryDirectory()
    Path(web_root.name, "index.html").write_text("local client fixture", encoding="utf-8")
    server = subprocess.Popen(
        [server_path, "--port=0", f"--web-root={web_root.name}"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    try:
        assert server.stdout is not None
        address = server.stdout.readline()
        match = re.search(r"localhost:(\d+)", address)
        assert match, f"Server did not start: {address!r}"
        port = int(match.group(1))
        codes = []

        def request(method, path, seat=None, fields=None, code=None):
            connection = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            headers = {}
            if seat is not None:
                headers["X-Seat-Code"] = codes[seat]
            if code is not None:
                headers["X-Seat-Code"] = code
            body = None
            if fields is not None:
                body = urllib.parse.urlencode(fields)
                headers["Content-Type"] = "application/x-www-form-urlencoded"
            connection.request(method, path, body=body, headers=headers)
            response = connection.getresponse()
            payload = response.read()
            status = response.status
            connection.close()
            if path.startswith("/api/"):
                return status, json.loads(payload)
            return status, payload

        names = ["Aki", "Beni", "Chika", "Dora"]
        for name in names[:3]:
            status, joined = request("POST", "/api/join", fields={
                "tableCode": "Friends", "name": name
            })
            assert status == 200, joined
            codes.append(joined["token"])
        assert request("GET", "/api/state", code=codes[0])[1]["players"] == names[:3]
        assert request("POST", "/api/start", code=codes[0])[0] == 409
        assert request("POST", "/api/join", fields={
            "tableCode": "friends", "name": "aki"
        })[0] == 409
        status, other = request("POST", "/api/join", fields={
            "tableCode": "other", "name": "Aki"
        })
        assert status == 200, other
        other_token = other["token"]
        assert request("GET", "/api/state", code=other_token)[1]["players"] == ["Aki"]
        assert request("POST", "/api/reconnect", code=other_token)[1]["stage"] == "lobby"
        status, joined = request("POST", "/api/join", fields={
            "tableCode": "friends", "name": names[3]
        })
        assert status == 200, joined
        codes.append(joined["token"])
        assert len(set(codes)) == 4
        assert request("POST", "/api/start", code=codes[1])[0] == 403
        assert request("POST", "/api/join", fields={
            "tableCode": "friends", "name": "Extra"
        })[0] == 409
        assert request("GET", "/api/state", code=codes[2])[1]["players"] == names
        assert request("POST", "/api/start", code=codes[0])[0] == 200
        assert request("POST", "/api/start", code=codes[0])[0] == 409
        by_seat = [None] * 4
        for token in codes:
            status, snapshot = request("GET", "/api/state", code=token)
            assert status == 200, snapshot
            by_seat[snapshot["seat"]] = token
            assert snapshot["game"]["seats"][snapshot["seat"]]["name"] in names
        codes = by_seat
        assert sorted(player["name"] for player in snapshot["game"]["seats"]) == sorted(names)
        assert request("GET", "/api/state", code=other_token)[1]["stage"] == "lobby"
        for name in ["Ena", "Fumi", "Gaku"]:
            assert request("POST", "/api/join", fields={
                "tableCode": "other", "name": name
            })[0] == 200
        assert request("POST", "/api/start", code=other_token)[0] == 200
        other_start = request("GET", "/api/state", code=other_token)[1]
        assert sorted(player["name"] for player in other_start["game"]["seats"]) == [
            "Aki", "Ena", "Fumi", "Gaku"
        ]

        def state(seat):
            status, snapshot = request("GET", "/api/state", seat=seat)
            assert status == 200, snapshot
            assert snapshot["seat"] == seat
            assert snapshot["protocolVersion"] == 1
            return snapshot

        assert request("GET", "/api/state")[0] == 401
        assert request("GET", "/api/state", code="bad")[0] == 401
        assert request("POST", "/api/reconnect")[0] == 401
        assert request("POST", "/api/reconnect", code="bad")[0] == 401
        assert request("POST", "/api/automation", fields={
            "autoWin": "true", "autoDeclineCalls": "false"
        })[0] == 401
        assert request("POST", "/api/automation", seat=1, fields={
            "autoWin": "sometimes", "autoDeclineCalls": "false"
        })[0] == 400
        status, preferred = request("POST", "/api/automation", seat=1, fields={
            "autoWin": "false", "autoDeclineCalls": "true"
        })
        assert status == 200, preferred
        assert preferred["automation"] == {
            "autoWin": False, "autoDeclineCalls": True
        }
        assert state(1)["automation"] == preferred["automation"]
        assert state(0)["automation"] == {
            "autoWin": False, "autoDeclineCalls": False
        }
        assert request("GET", "/api/state", code=other_token)[1]["automation"] == {
            "autoWin": False, "autoDeclineCalls": False
        }
        assert request("POST", "/api/automation", seat=1, fields={
            "autoWin": "false", "autoDeclineCalls": "true"
        }) == (200, preferred)
        status, enabled = request("POST", "/api/automation", seat=1, fields={
            "autoWin": "true", "autoDeclineCalls": "true"
        })
        assert status == 200 and enabled["automation"] == {
            "autoWin": True, "autoDeclineCalls": True
        }
        assert request("POST", "/api/automation", seat=0, fields={
            "autoWin": "false", "autoDeclineCalls": "true"
        })[0] == 200
        assert state(1)["automation"] == enabled["automation"]
        status, reconnected = request("POST", "/api/reconnect", seat=1)
        assert status == 200 and reconnected["automation"] == {
            "autoWin": False, "autoDeclineCalls": False
        }
        assert state(1)["automation"] == reconnected["automation"]
        assert state(0)["automation"] == {
            "autoWin": False, "autoDeclineCalls": True
        }
        assert request("POST", "/api/automation", seat=0, fields={
            "autoWin": "false", "autoDeclineCalls": "false"
        })[0] == 200
        status, cleared = request("POST", "/api/automation", seat=1, fields={
            "autoWin": "false", "autoDeclineCalls": "false"
        })
        assert status == 200 and not cleared["automation"]["autoDeclineCalls"]
        assert request("GET", "/") == (200, b"local client fixture")
        assert request("GET", "//etc/passwd")[0] == 404
        views = [state(seat) for seat in range(4)]
        for seat, snapshot in enumerate(views):
            assert snapshot["game"]["phase"] == "discard"
            assert all(action["kind"] != "draw" for action in snapshot["actions"])
            for other, player in enumerate(snapshot["game"]["seats"]):
                assert len(player["hand"]) == (14 if other == 0 else 13)
                assert all(tile["face"] is not None for tile in player["hand"]) == (seat == other)
            assert "displayToConcealedIndex" not in json.dumps(snapshot)
            assert "seed" not in json.dumps(snapshot)

        first = views[0]
        assert first["game"]["seats"][0]["drawnIndex"] is not None
        discard = next(action for action in first["actions"] if action["kind"] == "discard")
        assert views[1]["actions"] == []
        fields = {"version": 0, "requestId": "stale-0", "actionId": discard["id"]}
        assert request("POST", "/api/action", seat=0, fields=fields)[0] == 409
        fields["version"] = first["version"]
        fields["requestId"] = "first-discard"
        status, current = request("POST", "/api/action", seat=0, fields=fields)
        assert status == 200, current
        assert current["version"] > first["version"]
        assert request("GET", "/api/state", code=other_token)[1] == other_start
        assert current["game"]["phase"] != "draw"
        duplicate_status, duplicate = request("POST", "/api/action", seat=0, fields=fields)
        assert duplicate_status == 200 and duplicate == current
        assert state(0)["version"] == current["version"]
        assert request("POST", "/api/action", seat=0, fields={
            "version": current["version"], "requestId": "wrong-seat", "actionId": 0
        })[0] == 400
        assert all(tile["face"] is None for tile in state(1)["game"]["seats"][0]["hand"])

        start = time.monotonic()
        steps = 0
        saw_completed_hand = False
        used_call = False
        saw_chii_option = False
        pending_call = None
        saw_forced_pass = False
        saw_skipped_window = False
        while not current["finished"]:
            assert steps < 6500, "Match did not finish within the expected action count"
            assert time.monotonic() - start < 210, "Match took too long"
            phase = current["game"]["phase"]
            assert phase != "draw", "A forced draw reached a browser"
            if phase == "ended":
                assert current["lastHand"] is not None
                assert current["resultPending"]
                assert current["resultConfirmed"] == [False] * 4
                result = current["lastHand"]
                assert len(result["scores"]) == 4
                assert len(result["scoreChanges"]) == 4
                assert isinstance(result["payments"], list)
                if result["reason"] == "exhaustiveDraw":
                    assert len(result["tenpai"]) == len(result["waits"]) == 4
                    for seat, ready in enumerate(result["tenpai"]):
                        other_view = state((seat + 1) % 4)
                        hand = other_view["game"]["seats"][seat]["hand"]
                        if ready:
                            assert result["waits"][seat]
                            assert all(tile["face"] is not None for tile in hand)
                        else:
                            assert result["waits"][seat] == []
                            assert all(tile["face"] is None for tile in hand)
                else:
                    assert result["waits"] is None
                for winner in result["winners"]:
                    assert winner["yaku"]
                    assert winner["winningTile"]["type"] in range(34)
                for confirming_seat in range(4):
                    snapshot = state(confirming_seat)
                    assert snapshot["game"]["phase"] == "ended"
                    actions = snapshot["actions"]
                    assert len(actions) == 1 and actions[0]["kind"] == "confirmResult"
                    fields = {"version": snapshot["version"],
                              "requestId": f"confirm-{steps}-{confirming_seat}",
                              "actionId": actions[0]["id"]}
                    status, current = request("POST", "/api/action", seat=confirming_seat,
                                              fields=fields)
                    assert status == 200, current
                    if confirming_seat < 3:
                        assert current["game"]["phase"] == "ended"
                        assert current["resultConfirmed"][confirming_seat]
                        assert state(confirming_seat)["actions"] == []
                        assert request("POST", "/api/action", seat=confirming_seat,
                                       fields=fields) == (200, current)
                    else:
                        assert current["game"]["phase"] != "ended"
                        assert current["resultConfirmed"] == [False] * 4
                saw_completed_hand = True
                steps += 4
                continue
            if phase == "discard":
                candidates = [current["game"]["currentPlayer"]]
            else:
                candidates = list(range(4))
            chosen = None
            for seat in candidates:
                snapshot = state(seat)
                actions = snapshot["actions"]
                assert all(action["kind"] != "draw" for action in actions)
                for action in actions:
                    if action["kind"] == "chii":
                        shown = re.findall(r"([1-9])([mps])", action["label"])
                        assert len(shown) == 2, action["label"]
                        assert shown[0][1] == shown[1][1], action["label"]
                        assert int(shown[0][0]) < int(shown[1][0]), action["label"]
                        saw_chii_option = True
                if phase == "reaction":
                    assert not (len(actions) == 1 and actions[0]["kind"] == "pass")
                if actions:
                    priority = ("tenpai", "pass") if phase == "drawReveal" else \
                        ("chii", "pon", "pass", "draw", "discard") if not used_call \
                        else ("pass", "draw", "discard")
                    offer = next((action for kind in priority for action in actions
                                  if action["kind"] == kind), actions[0])
                    chosen = seat, snapshot, offer
                    break
            assert chosen is not None, f"No seat can act in phase {phase}"
            seat, snapshot, offer = chosen
            action_fields = {
                "version": snapshot["version"],
                "requestId": f"step-{steps}",
                "actionId": offer["id"],
            }
            status, current = request("POST", "/api/action", seat=seat,
                                      fields=action_fields)
            assert status == 200, current
            if current["version"] > snapshot["version"] + 1:
                if not saw_forced_pass:
                    repeated_status, repeated = request("POST", "/api/action",
                                                        seat=seat, fields=action_fields)
                    assert repeated_status == 200 and repeated == current
                    assert request("POST", "/api/action", seat=seat, fields={
                        "version": snapshot["version"],
                        "requestId": "stale-after-auto-pass",
                        "actionId": offer["id"],
                    })[0] == 409
                saw_forced_pass = True
                if offer["kind"] == "discard" and current["game"]["phase"] != "reaction":
                    saw_skipped_window = True
            if offer["kind"] in ("chii", "pon"):
                used_call = True
                pending_call = (seat, offer["kind"])
            if pending_call and current["game"]["phase"] != "reaction":
                caller, call_kind = pending_call
                called_meld = current["game"]["seats"][caller]["melds"][-1]
                assert called_meld["kind"] == call_kind
                assert called_meld["sourceOffset"] in (1, 2, 3)
                assert isinstance(called_meld["calledIndex"], int)
                assert called_meld["addedKan"] is False
                pending_call = None
            if current["lastHand"] is not None:
                saw_completed_hand = True
            steps += 1
        assert saw_completed_hand
        assert used_call
        assert saw_chii_option
        assert saw_forced_pass
        assert saw_skipped_window
        assert len(current["standings"]) == 4
        assert sorted(item["rank"] for item in current["standings"]) == [1, 2, 3, 4]
        print(f"Local server: four private seats completed a match in {steps} actions")
    finally:
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait(timeout=5)
        web_root.cleanup()


if __name__ == "__main__":
    main(sys.argv[1])
