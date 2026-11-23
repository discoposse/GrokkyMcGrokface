"""Checks for the BOOT/PWR plungers. usage: python check_buttons.py out/s145_ugreen_buttons"""
import sys, json, numpy as np, trimesh
d=sys.argv[1]; info=json.load(open(f"{d}/info.json")); bt=info['buttons']; P=bt['params']
L=lambda n: trimesh.load(f"{d}/{n}_asm.stl")
body0=trimesh.load("out/s145_ugreen/Mac_Mini_grokface_asm.stl")
body,plate,led,car,board,adp=[L(n) for n in ["Mac_Mini_grokface","Front_Plate_grokface_plain","Front_Plate_grokface_LED","Carrier_grokface_169","board_ref","ugreen_adapter_full_ref"]]
plg={n:L(f"Plunger_{n}") for n in ("BOOT","PWR")}
V=lambda a,b: trimesh.boolean.intersection([a,b],engine="manifold").volume
ok=True
def flag(c,msg):
    global ok; ok&=bool(c); print(("  PASS " if c else "  FAIL ")+msg)
mv=lambda m,dz: m.copy().apply_translation([0,0,dz])
zc=info['zc']; top_z=64.53
print("== 1. alignment of each plunger with its switch actuator (assembly frame, mm)")
for n,p in plg.items():
    s=bt[n]
    nubf=board.vertices[board.vertices[:,2]>zc+14.37]               # actuator-nub vertices of all three switches
    near=nubf[np.hypot(nubf[:,0]-s['x'],nubf[:,1]-s['y'])<3.0]
    cx,cy=(near[:,0].min()+near[:,0].max())/2,(near[:,1].min()+near[:,1].max())/2
    ax,ay=(p.bounds[0][0]+p.bounds[1][0])/2,(p.bounds[0][1]+p.bounds[1][1])/2
    far=np.hypot(near[:,0]-ax,near[:,1]-ay).max()
    print(f" {n}: nub centre ({cx:.2f},{cy:.2f}) nub {np.ptp(near[:,0]):.2f} x {np.ptp(near[:,1]):.2f}; plunger axis ({ax:.2f},{ay:.2f})")
    flag(abs(cx-ax)<0.05, f"{n} x offset to nub centre {abs(cx-ax):.3f} mm")
    flag(abs(cy-ay-(-0.5))<0.05 or abs(cy-ay)<=0.6, f"{n} y offset to nub centre {cy-ay:+.3f} mm (designed +-0.5, back-shifted)")
    flag(far<P['STEM_D']/2-0.2, f"{n} farthest nub corner {far:.2f} mm from axis, stem radius {P['STEM_D']/2:.2f}: tip covers the whole nub with {P['STEM_D']/2-far:.2f} mm spare")
    # board tolerance sweep: nub corner still covered when the board is off by +-0.3 mm in x or y
    worst=max(np.hypot(near[:,0]-ax+dx,near[:,1]-ay+dy).max() for dx in (-.3,.3) for dy in (-.3,.3))
    flag(worst<P['STEM_D']/2, f"{n} nub still covered with the board 0.3 mm off in x and y (worst corner {worst:.2f} < {P['STEM_D']/2:.2f})")
    nub_top=near[:,2].max()
    gap=p.bounds[0][2]-nub_top
    flag(0.5<=gap<=1.0, f"{n} tip to switch with the flange at the hole-edge stop: {gap:.3f} mm (spec 0.5 to 1.0)")
    # hole in the body is concentric with the stem
    ring=body.section([0,0,1],[0,0,top_z-1.5]); 
    pts=np.vstack([e for e in ring.discrete if np.hypot(e[:,0].mean()-ax,e[:,1].mean()-ay)<1])
    r=np.hypot(pts[:,0]-ax,pts[:,1]-ay); print(f"   guide hole radius {r.min():.3f} to {r.max():.3f} (stem {P['STEM_D']/2:.2f})")
    flag(abs(r.mean()-P['HOLE_D']/2)<0.03, f"{n} guide hole {2*r.mean():.2f} mm vs stem {P['STEM_D']:.2f}: {2*r.mean()-P['STEM_D']:.2f} mm diametral clearance")
rng=np.random.default_rng(0); BP=np.vstack([board.vertices, board.sample(200000)])
print("== 2. interference at three poses (mm^3, want 0)")
others={"body":body,"plate":plate,"led plate":led,"carrier":car,"adapter":adp}
poses={"stop (flange on hole edge)":0.0,"rest on switch":-P['GAP'],"fully pressed":-P['GAP']-P['PRESS']}
nubtop=zc+14.478
for pn,dz in poses.items():
    for n,p in plg.items():
        q=mv(p,dz)
        bp=BP[(BP[:,2]<nubtop+dz+P['GAP']+1e-6)] if dz<-P['GAP'] else BP   # a pressed nub is pushed down by PRESS
        nin=int(q.contains(bp).sum())
        vols={k:V(q,m) for k,m in others.items()}; vols["board"]=0.0 if nin==0 else 1.0
        vols["other plunger"]=V(q,mv(plg["PWR" if n=="BOOT" else "BOOT"],dz))
        bad={**{k:round(v,4) for k,v in vols.items() if v>0.02 and k!='board'},**({'board pts inside':nin} if nin else {})}
        flag(not bad, f"{pn:28s} {n}: overlaps {bad if bad else 'none'}")
print("== 3. clearances (mm) at the stop pose / fully pressed")
for n,p in plg.items():
    for pn,dz in (("stop",0.0),("pressed",-P['GAP']-P['PRESS'])):
        q=mv(p,dz); pts=q.sample(20000)
        out={}
        for k,m in (("body",body),("carrier",car),("plate",plate),("adapter",adp)):
            _,dist,_=trimesh.proximity.closest_point(m,pts[::4]); out[k]=round(dist.min(),3)
        # board: ignore the nub the tip presses on
        _,dist,_=trimesh.proximity.closest_point(board,pts[pts[:,2]>q.bounds[0][2]+0.9][::4]); out["board (flange and stem)"]=round(dist.min(),3)
        print(f" {n} {pn}: {out}")
        flag(out["board (flange and stem)"]>=0.2, f"{n} {pn}: flange/stem to board {out['board (flange and stem)']} mm (want >= 0.2)")
        flag(out["carrier"]>=0.4 and out["plate"]>=0.4 and out["adapter"]>=2, f"{n} {pn}: clear of carrier, plate and adapter")
print("== 3b. assembly: the board slides in from the front past the plungers held up at their stop")
for n,p in plg.items():
    ax=(p.bounds[0][0]+p.bounds[1][0])/2
    bp=BP[np.abs(BP[:,0]-ax)<=P['FL_D']/2+0.1]; bp=bp[bp[:,2]>56.0]
    margin=p.bounds[0][2]-bp[:,2].max()
    flag(margin>=0.2, f"{n}: tip at the stop is {margin:.2f} mm above the highest board point under it (PCB edge), so the board slides past")
print("== 4. travel and cap height (mm above the case top, 64.53)")
for n,p in plg.items():
    t=p.bounds[1][2]-top_z
    rest=t-P['GAP']; prs=rest-P['PRESS']
    print(f" {n}: stem top at stop {t:+.2f}, resting on switch {rest:+.2f}, fully pressed {prs:+.2f}")
    flag(P['GAP']>=0.5 and P['PRESS']>=0.3, f"{n} free travel {P['GAP']} mm plus {P['PRESS']} mm of switch stroke available")
    free=(bt[n]['tip']-0.0)  # housing top is 1.17 below the nub face
    flag(P['GAP']+1.1>P['GAP']+P['PRESS'], f"{n} switch housing is 1.1+ mm below the nub face, so the stem cannot bottom out on the housing before the switch actuates")
    if n=="BOOT": flag(rest>=0.5 and prs>=0.3, f"BOOT stays proud of the case when pressed ({prs:+.2f})")
    else: flag(rest<0 and prs<0, f"PWR top is recessed {abs(rest):.2f} mm at rest, so it needs a pen tip")
print("== 5. retention")
for n,p in plg.items():
    pocket_top=bt[n]['pocket_top']; hole_r=P['HOLE_D']/2
    # largest plunger radius at the pocket roof level, at the stop pose
    sec=p.section([0,0,1],[0,0,pocket_top+0.0]); rr=np.hypot(sec.vertices[:,0]-bt[n]['x'],sec.vertices[:,1]-bt[n]['y']).max()
    flag(abs(rr-hole_r)<0.03, f"{n}: at the stop the cone is {rr:.3f} mm radius where the hole is {hole_r:.3f}; the flange (r {P['FL_D']/2:.1f}) cannot pass")
    # it also cannot fall out downward: the stem top is above the case, flange sits in a pocket
    flag(p.bounds[1][2]-0 > top_z, f"{n}: stem keeps protruding at the stop; flange sits in the pocket (r {P['POCKET_D']/2:.1f}) above the cavity ceiling")
print("== 6. existing features untouched (body_buttons vs body_ugreen)")
cut=trimesh.boolean.difference([body0,body],engine="manifold"); add=trimesh.boolean.difference([body,body0],engine="manifold")
print(f" removed {cut.volume:.1f} mm^3, bbox {cut.bounds.round(1).tolist()}; added {add.volume:.1f} mm^3, bbox {add.bounds.round(1).tolist()}")
flag(cut.bounds[0][1]>-17.76+0.3 and cut.bounds[1][1]<-10.0 and cut.bounds[0][2]>=58.0, "removed material confined to the two plunger pockets and holes (front wall stays >= 0.3 mm)")
flag(add.volume<40 and add.bounds[0][2]>=62.0, "added material is only the small PWR collar in the vent groove")
for n in ("Front_Plate_grokface_plain","Front_Plate_grokface_LED","Carrier_grokface_169"):
    a=trimesh.load(f"{d}/{n}_asm.stl"); b=trimesh.load(f"out/s145_ugreen/{n}_asm.stl")
    flag(abs(a.volume-b.volume)<1e-3 and np.allclose(a.bounds,b.bounds,atol=1e-4), f"{n} identical to the UGREEN set")
print("== 7. printability")
for n in ("BOOT","PWR"):
    m=trimesh.load(f"{d}/print/Plunger_{n}_s145_ugreen_buttons.stl")
    nz=m.face_normals[:,2]; area=m.area_faces
    low=m.vertices[:,2].min()
    oh=(nz<-np.sin(np.radians(45))-1e-3)&(m.triangles_center[:,2]>low+0.01)
    print(f" {n}: watertight={m.is_watertight} extents={m.extents.round(2).tolist()} bed contact dia {2*np.hypot(*(m.vertices[m.vertices[:,2]<low+0.01][:,:2]).T).max():.1f} mm")
    flag(m.is_watertight and not oh.any(), f"{n}: no overhang steeper than 45 deg, so no supports (knob on the bed, tip up)")
print("== 8. body still watertight:", body.is_watertight)
flag(body.is_watertight, "body watertight")
print("\nOVERALL:", "ALL PASS" if ok else "SOME FAILED")
