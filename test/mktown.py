import json, math
lat0, lon0 = 39.2200, -106.0000
dy = 0.0018   # ~200 m
dx = 0.0023
nid = [1000000000000]  # big ids (64-bit) on purpose
nodes = {}
def node(la, lo):
    key = (round(la, 7), round(lo, 7))
    if key not in nodes:
        nid[0] += 1; nodes[key] = nid[0]
    return nodes[key]
ways = []
def street(pts, tags):
    ids = []
    for (a, b), (c, d) in zip(pts, pts[1:]):
        for k in range(4):
            t = k / 4
            ids.append(node(a + (c - a) * t, b + (d - b) * t))
    ids.append(node(*pts[-1]))
    ways.append({"type": "way", "id": len(ways) + 1, "nodes": ids, "tags": tags})
N = 8
for i in range(N):
    la = lat0 + i * dy
    t = {"highway": "residential", "name": f"{i+1}th Street"}
    if i == 3: t["oneway"] = "yes"          # eastbound only
    if i == 5: t["oneway"] = "-1"           # westbound only (drawn eastward)
    street([(la, lon0 + j * dx) for j in range(N)], t)
for j in range(N):
    lo = lon0 + j * dx
    street([(lat0 + i * dy, lo) for i in range(N)], {"highway": "tertiary" if j == 4 else "residential", "name": chr(65 + j) + " Avenue"})
# a primary diagonal highway
street([(lat0 + i * dy, lon0 + i * dx) for i in range(N)], {"highway": "primary", "ref": "US 285", "name": "Main Highway"})
# an unrelated footpath that must be ignored
street([(lat0, lon0), (lat0 + dy, lon0 + dx * 0.5)], {"highway": "footway"})
els = ways + [{"type": "node", "id": i, "lat": k[0], "lon": k[1]} for k, i in nodes.items()]
json.dump({"version": 0.6, "elements": els}, open("town.json", "w"))
print(len(ways), "ways", len(nodes), "nodes")
