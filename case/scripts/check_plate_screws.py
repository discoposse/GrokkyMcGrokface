import json, trimesh, numpy as np
D="out/s145_ugreen_buttons"; info=json.load(open(f"{D}/info.json"))
L=lambda n: trimesh.load(f"{D}/{n}_asm.stl")
body,plain,led,car,board=[L(n) for n in ("Mac_Mini_grokface","Front_Plate_grokface_plain","Front_Plate_grokface_LED","Carrier_grokface_169","board_ref")]
inter=lambda a,b: trimesh.boolean.intersection([a,b],engine="manifold")
def vol(a,b):
    m=inter(a,b); return 0.0 if m.is_empty else m.volume
print("watertight", {k:v.is_watertight for k,v in dict(body=body,plain=plain,led=led,car=car).items()})
for pn,p in (("plain",plain),("LED",led)):
    print(f"[{pn}] overlap with body {vol(p,body):.4f} mm3, carrier {vol(p,car):.4f} mm3")
from trimesh.creation import cylinder
def Cy(x,z,y0,y1,d):
    T=trimesh.transformations.rotation_matrix(np.pi/2,[1,0,0]); T[:3,3]=[x,(y0+y1)/2,z]
    return cylinder(radius=d/2,height=abs(y1-y0),sections=64,transform=T)
for s in info["plate_screws"]:
    x,z=s["x"],s["z"]
    # M2 screw: 2.0 shank from the head seat to the pilot end, 3.8 head
    shank=Cy(x,z,s["seat_y"],s["seat_y"]+10.0,2.0)
    for pn,p in (("plain",plain),("LED",led)):
        # radial clearance of the shank in the plate hole: grow the shank until it touches
        cl=0
        for r in np.arange(1.0,1.5,0.01):
            if vol(Cy(x,z,s["seat_y"]+0.01,s["body_face"]-0.01,2*r),p)>1e-4: cl=r-1.0; break
        hits=p.ray.intersects_location([[x,-100,z]],[[0,1,0]])[0]
        print(f"[{pn}] screw x={x:.2f}: plate hole radial clearance {cl:.2f} mm, axis clear of plate: {len(hits)==0 or np.all(np.sort(hits[:,1])<s['seat_y']+0.01)}")
    # pilot in body
    pil=0
    for r in np.arange(0.6,1.2,0.01):
        if vol(Cy(x,z,s["body_face"]+0.5,s["pilot_end"]-0.05,2*r),body)>1e-4: pil=r; break
    eng8 = s["seat_y"]+8.0 - s["body_face"]; eng10 = s["seat_y"]+10.0 - s["body_face"]
    print(f"  body pilot radius {pil:.2f} (dia {2*pil:.2f}), depth {s['pilot_end']-s['body_face']:.1f}; thread engagement M2x8 {eng8:.1f} mm, M2x10 {eng10:.1f} mm")
    # wall around the pilot: distance from pilot axis to body underside / other cavities
    m=Cy(x,z,s["body_face"],s["pilot_end"],2*pil+2*1.5)
    print(f"  leg to body gap {s['gap']:.2f} mm, closed by a pad of the same height at each screw")
    print(f"  solid 1.5 mm wall around pilot: {vol(m,body)/m.volume*100:.1f}% filled")
# clearances elsewhere (unchanged geometry), sampled gaps plate to body
def gap_y(x,z):
    a=plain.ray.intersects_location([[x,-100,z]],[[0,1,0]])[0]; b=body.ray.intersects_location([[x,-100,z]],[[0,1,0]])[0]
    return np.sort(a[:,1]), np.sort(b[:,1])
for x,z in [(30,60),(48.34,62),(70,40)]:
    a,b=gap_y(x,z); print(f"face gap at x={x} z={z}: plate back {a[-1]:.2f}, body front {b[0]:.2f}, gap {b[0]-a[-1]:.2f}")
lcd = board.bounds[0][1]; print(f"LCD glass front y {lcd:.2f} vs plate back {info['ty']-1.56:.2f} (gap {lcd-(info['ty']-1.56-0.05):.2f} design 0.05)")
def gap_z(x,y):
    a=plain.ray.intersects_location([[x,y,-50]],[[0,0,1]])[0]; b=body.ray.intersects_location([[x,y,-50]],[[0,0,1]])[0]
    a=np.sort(a[:,2]); b=np.sort(b[:,2]); return a,b
for x in (34.34,62.35):
    a,b=gap_z(x,-15.0); top=a[a<b[0]].max(); print(f"shelf to body nose gap at x={x} y=-15: shelf top {top:.2f}, nose underside {b[0]:.2f}, gap {b[0]-top:.2f}")
