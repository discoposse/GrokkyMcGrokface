import sys, trimesh, numpy as np, json
d=sys.argv[1]
L=lambda n: trimesh.load(f"{d}/{n}_asm.stl")
body,plate,led,car,board=[L(n) for n in ["Mac_Mini_grokface","Front_Plate_grokface_plain","Front_Plate_grokface_LED","Carrier_grokface_169","board_ref"]]
adp,plug,boot=L("ugreen_adapter_ref"),L("ugreen_plug_ref"),L("cable_boot_ref")
V=lambda a,b: round(trimesh.boolean.intersection([a,b],engine="manifold").volume,3)
print("== part overlaps (mm^3, want 0)")
for an,a in [("carrier",car),("plate",plate),("led",led)]:
    print(f" {an}∩body", V(a,body))
print(" carrier∩plate", V(car,plate), " carrier∩led", V(car,led))
print("== adapter (body+collar) overlaps")
for n,m in [("body",body),("plate",plate),("led",led),("carrier",car)]: print(f" adapter∩{n}", V(adp,m))
bpts=np.vstack([board.vertices, board.sample(150000)])
print(" board pts inside adapter body+collar:", int(adp.contains(bpts).sum()))
print("== plug overlaps (board excluded: it sits in the receptacle)")
for n,m in [("body",body),("plate",plate),("carrier",car)]: print(f" plug∩{n}", V(plug,m))
print("== 22 mm cable boot + 4 mm cord")
for n,m in [("body",body),("carrier",car),("adapter",adp)]: print(f" boot∩{n}", V(boot,m))
print("== clearances (mm)")
pts=adp.sample(30000)
for n,m in [("body",body),("plate",plate),("led",led),("carrier",car),("board",board)]:
    _,dist,_=trimesh.proximity.closest_point(m,pts[::6]); print(f" min adapter-{n}", round(dist.min(),3))
# board still clear (as before)
rng=np.random.default_rng(0)
bp=np.vstack([board.vertices[rng.choice(len(board.vertices),60000,replace=False)], board.sample(40000)])
for n,m in [("body",body),("plate",plate),("carrier",car)]:
    inside=np.concatenate([m.contains(c) for c in np.array_split(bp,20)]); print(f" board pts inside {n}: {inside.sum()}")
print("== printability")
for n,m in [("body",body),("plate",plate),("led",led),("carrier",car)]:
    print(f" {n}: watertight={m.is_watertight} winding={m.is_winding_consistent} vol={m.volume:.0f} bodies={len(m.split(only_watertight=False))}")
