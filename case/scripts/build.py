"""Grokface remix of 'Working Macintosh Mini' (whosdadog, Thingiverse 7404989, CC BY-NC-SA)
for Waveshare ESP32-S3-LCD-1.69 mounted LANDSCAPE (280x240). Units mm."""
import sys, json, numpy as np, trimesh
from trimesh.creation import box as tbox, cylinder as tcyl
ARGS=[a for a in sys.argv[1:] if not a.startswith("--")]
UGREEN = "--ugreen" in sys.argv
BUTTONS = "--buttons" in sys.argv
S = float(ARGS[0]) if ARGS else 1.45
OUT = f"out/s{int(round(S*100))}" + ("_ugreen" if UGREEN else "") + ("_buttons" if BUTTONS else "")

# ---------------- UGREEN 90-degree USB-C adapter (model 85234, B0FNCT8NS7) ----------------
# Body 21.5 x 11.9 mm and 14.4 mm over the plug come from UGREEN's dimensioned listing image.
# Thickness 6 mm is the listing's L x W x H (21 x 12 x 6); 6.1 measured off the side-view drawing.
# Plug length, collar and plug offset are scaled off the drawing (ASSUMED, +-0.5 mm). Measure them.
ADP_L        = 21.5   # body length, front (elbow) end to socket face
ADP_W        = 11.9   # body width (parallel to the plug's wide side)
ADP_T        = 6.1    # body thickness
ADP_COLLAR   = 1.6    # black collar between body face and the plug's metal
ADP_PLUG_LEN = 6.7    # exposed male plug metal (14.4 = ADP_T + ADP_COLLAR + ADP_PLUG_LEN)
ADP_PLUG_OFF = 3.6    # plug centreline to the elbow (front) end of the body
ADP_SEAT_GAP = 0.0    # extra gap between collar and board edge if the plug doesn't seat fully
# The bend lies in the plug's THIN plane (photos): the body runs perpendicular to the PCB, so it
# points straight back (socket faces the rear). Plugged in flipped it would point at the screen and
# cannot fit; the cradle only accepts the rear-pointing way.
# cradle on the carrier foot
CR_SIDE_CLR  = 0.20   # per side, adapter to cradle wall
CR_BED_GAP   = 0.30   # adapter underside to cradle bed (bed never pushes the board up)
CR_WALL_T    = 1.6
CR_WALL_H    = 4.0    # wall height above the bed
CR_END_GAP   = 0.5    # walls stop this far short of the socket face
PLATE_RELIEF = 0.8    # pocket in the front plate's back where the elbow sits
PLATE_RELIEF_MARGIN = 0.6
# captive cable: plug inside, cord out a slot in the back wall (open at the bottom)
OM_W, OM_H   = 12.4, 8.4  # overmold pocket size (cable plug boot, + clearance)
OM_POCKET_D  = 8.0    # pocket depth into the back wall -> boots up to ~22 mm fit
OM_MAX_L     = 22.0   # longest boot the layout is checked against
CORD_SLOT    = 4.4    # cord slot width (cord dia + ~0.4)
FOOT_KEEP    = 2.0    # min carrier foot left under the boot relief
# front plate screws: two M2 screws go in from the front under the chin, through the plate's
# lower leg and into the solid base of the body. Hidden under the chin, no supports needed.
PS_DX        = 9.66   # x offset from the centre line at 1:1 (14.0 mm at s145)
PS_Z         = 3.1    # screw axis height at 1:1 (4.5 mm at s145), below the shelf, in solid base
PS_CLR_D     = 2.4    # clearance hole in the plate (M2, 0.2 per side)
PS_PILOT_D   = 1.6    # pilot in the body, M2 self taps into PLA or PETG
PS_PILOT_L   = 9.0    # pilot depth into the body (M2 x 8 or M2 x 10 screw)
PS_PAD_D     = 6.0    # pad on the leg back that closes the leg to body gap at each screw
PS_SPOT_D    = 4.6    # flat seat for the screw head on the slanted leg front
USBC_B = dict(by=-1.767, bz=-2.91, face_bx=-14.86, pcb_bx=-15.04)  # board-frame, from Waveshare STEP
import os; os.makedirs(OUT, exist_ok=True)
def B(x0,x1,y0,y1,z0,z1):
    return tbox(extents=[x1-x0,y1-y0,z1-z0], transform=trimesh.transformations.translation_matrix([(x0+x1)/2,(y0+y1)/2,(z0+z1)/2]))
def Cz(x,y,z0,z1,d,sec=48):
    return tcyl(radius=d/2,height=z1-z0,sections=sec,transform=trimesh.transformations.translation_matrix([x,y,(z0+z1)/2]))
def Cy(x,z,y0,y1,d,sec=48):
    T=trimesh.transformations.rotation_matrix(np.pi/2,[1,0,0]); T[:3,3]=[x,(y0+y1)/2,z]
    return tcyl(radius=d/2,height=abs(y1-y0),sections=sec,transform=T)
def rrect_y(cx,cz,w,h,r,y0,y1):
    """rounded rectangle prism along y"""
    parts=[B(cx-w/2+r,cx+w/2-r,y0,y1,cz-h/2,cz+h/2),B(cx-w/2,cx+w/2,y0,y1,cz-h/2+r,cz+h/2-r)]
    for sx in (-1,1):
        for sz in (-1,1): parts.append(Cy(cx+sx*(w/2-r),cz+sz*(h/2-r),y0,y1,2*r))
    return trimesh.boolean.union(parts,engine="manifold")
U=lambda *m: trimesh.boolean.union(list(m),engine="manifold")
D=lambda a,*m: trimesh.boolean.difference([a]+list(m),engine="manifold")
I=lambda *m: trimesh.boolean.intersection(list(m),engine="manifold")

sc=trimesh.transformations.scale_matrix(S)
body=trimesh.load("src/Mac_Mini.stl"); body.apply_transform(sc)
plateLED=trimesh.load("src/Front_Plate_LED.stl"); plateLED.apply_transform(sc)
platePlain=trimesh.load("src/Front_Plate_Plain_assembled.stl"); platePlain.apply_transform(sc)
board=trimesh.load("src/board_1_69.stl")

# --- original geometry (measured at 1:1) scaled ---
cav_x0,cav_x1 = 19.96*S, 46.72*S
floor_z, ceil_z = 10.747*S, 40.473*S
plate_back = -12.587*S
xc = 33.34*S
ap_zc_orig = (20.98+40.3)/2*S

# --- board placement (landscape: board +X(buttons)->world +Z, board +Y -> world -X, LCD(+Z)->world -Y) ---
MOD = dict(x0=-15.04,x1=15.04,y0=-20.52,y1=17.49,ztop=1.56,zback=-5.74)
AA = (27.96,32.64)           # active area, centred on board origin
STANDOFF_Z = -3.74
HOLES = [(13.09,-15.93),(-12.91,-15.93),(-12.91,13.07),(13.09,13.07)]  # board XY, female M2 SMT standoffs
CLR=0.35
zc = min(ap_zc_orig, ceil_z - MOD['x1'] - CLR)        # keep module under ceiling
x0 = xc                                               # AA centred on the Mac
ty = plate_back + 0.05 + MOD['ztop']
R = np.array([[0,-1,0,x0],[0,0,-1,ty],[1,0,0,zc],[0,0,0,1]],float)
def b2w(xb,yb,zb): return (R@[xb,yb,zb,1])[:3]
board.apply_transform(R)
standoff_y = b2w(0,0,STANDOFF_Z)[1]
mod_xmin, mod_xmax = x0-MOD['y1'], x0-MOD['y0']
mod_zmin, mod_zmax = zc+MOD['x0'], zc+MOD['x1']
board_yback = b2w(0,0,MOD['zback'])[1]

# --- 1. body: right-wall relief for LCD tail, plug old floor hole, new floor slot ---
relief_x1 = max(cav_x1, mod_xmax + CLR)
hull = body.convex_hull
mods=[]
if relief_x1 > cav_x1+0.01:
    relief = B(cav_x1-0.5, relief_x1, plate_back+0.3-1, board_yback+1.0, mod_zmin-0.6, mod_zmax+0.6)
    body = D(body, relief); mods.append(f"right wall relief {relief_x1-cav_x1:.2f} mm deep")
# plug original carrier screw hole (2.5 mm at 1:1, now {2.5*S:.2f})
plug = I(Cz(33.34*S, 9.78*S, -1, floor_z, 2.5*S+0.6), hull)
body = U(body, plug)

# carrier foot / screw position
pad_d, pad_h, plate_t = 4.2, 2.6, 3.1
car_y0 = standoff_y + pad_h          # carrier plate front face
car_y1 = car_y0 + plate_t
foot_len, foot_t = 13.0, 4.5
foot_y1 = car_y1 + foot_len
scr_x, scr_y = x0 - 9.0*S/1.45, (car_y1 + foot_y1)/2
# floor underside z at screw point
loc,_,_ = body.ray.intersects_location([[scr_x,scr_y,-50]],[[0,0,1]])
under_z = np.sort(loc[:,2])[0]
slot_len = 5.0
floor_keep = 3.0
slot = U(B(scr_x-1.2, scr_x+1.2, scr_y-slot_len/2+1.2, scr_y+slot_len/2-1.2, under_z-1, floor_z+1),
         Cz(scr_x, scr_y-slot_len/2+1.2, under_z-1, floor_z+1, 2.4), Cz(scr_x, scr_y+slot_len/2-1.2, under_z-1, floor_z+1, 2.4))
cb = U(B(scr_x-2.25, scr_x+2.25, scr_y-slot_len/2+2.25, scr_y+slot_len/2-2.25, under_z-1, floor_z-floor_keep),
       Cz(scr_x, scr_y-slot_len/2+2.25, under_z-1, floor_z-floor_keep, 4.5), Cz(scr_x, scr_y+slot_len/2-2.25, under_z-1, floor_z-floor_keep, 4.5))
body = D(body, slot, cb)

# --- 2. front plates: fill old aperture with a slab on the flat back, cut new AA aperture ---
apW, apH = AA[1]+0.5, AA[0]+0.5     # landscape: board Y (32.64) is horizontal
slab_t = 1.6
old_ap = B(20.32*S-0.2, 46.35*S+0.2, plate_back-slab_t, plate_back, 20.98*S-0.2, 40.3*S+0.2)
def remix_plate(p):
    # slab: fill only inside old aperture region (between frame), coplanar with back
    q = U(p, old_ap)
    q = D(q, rrect_y(x0, zc, apW, apH, 1.2, plate_back-10, plate_back+1))
    return q
newLED = remix_plate(plateLED); newPlain = remix_plate(platePlain)

# --- 3. new carrier ---
car_x0, car_x1 = cav_x0+0.25, cav_x1-0.25
hz = [b2w(hx,hy,0)[2] for hx,hy in HOLES]; hxw=[b2w(hx,hy,0)[0] for hx,hy in HOLES]
car_ztop = min(max(hz)+4.0, ceil_z-0.5)
frame = B(car_x0, car_x1, car_y0, car_y1, floor_z, car_ztop)
win = B(min(hxw)+3.5, max(hxw)-3.5, car_y0-1, car_y1+1, min(hz)+3.5, max(hz)-3.5)
usb_x = b2w(0,-1.76,0)[0]
notch = B(usb_x-8, usb_x+8, car_y0-1, car_y1+1, floor_z-1, mod_zmin-0.5)
foot = B(car_x0, car_x1, car_y1-0.01, foot_y1, floor_z, floor_z+foot_t)
car = D(U(frame, foot), win, notch)
pads = [Cy(x,z,standoff_y, car_y0+0.01, pad_d) for x,z in zip(hxw,hz)]
car = U(car, *pads)
holes = [Cy(x,z,standoff_y-1, car_y1+1, 2.3) for x,z in zip(hxw,hz)]
insert = Cz(scr_x, scr_y, floor_z-1, floor_z+3.8, 3.2)
# keep-outs for board-back parts that stick out past the standoff plane (from Waveshare STEP), +0.5 mm
KO = [(-14.86,-7.14,-6.55,3.03),(-13.86,-8.66,3.77,11.42),(-8.91,5.44,-15.03,-9.92),(5.85,10.2,-15.03,-10.98)]
kos=[]
for xb0,xb1,yb0,yb1 in KO:
    c1=b2w(xb0-0.5,yb0-0.5,0); c2=b2w(xb1+0.5,yb1+0.5,0)
    kos.append(B(min(c1[0],c2[0]),max(c1[0],c2[0]), standoff_y-1, car_y0+0.6, min(c1[2],c2[2]),max(c1[2],c2[2])))
car = D(car, *holes, insert, *kos)

# --- UGREEN adapter integration ---
adp=None; ug={}
if UGREEN:
    pc = b2w(USBC_B['face_bx'],USBC_B['by'],USBC_B['bz'])      # receptacle face centre
    pcb_z = b2w(USBC_B['pcb_bx'],0,0)[2]
    ax_x, ax_y = pc[0], pc[1]
    a_top = min(pc[2], pcb_z) - ADP_COLLAR - ADP_SEAT_GAP
    a_bot = a_top - ADP_T
    a_y0 = ax_y - ADP_PLUG_OFF; a_y1 = a_y0 + ADP_L                 # elbow end, socket face
    a_zc = (a_top + a_bot)/2
    adp_body = B(ax_x-ADP_W/2, ax_x+ADP_W/2, a_y0, a_y1, a_bot, a_top)
    adp_collar = B(ax_x-4.9, ax_x+4.9, ax_y-2.6, ax_y+2.6, a_top-0.01, a_top+ADP_COLLAR)
    adp_plug = B(ax_x-4.125, ax_x+4.125, ax_y-1.2, ax_y+1.2, a_top+ADP_COLLAR, a_top+ADP_COLLAR+ADP_PLUG_LEN)
    adp = U(adp_body, adp_collar)
    # cradle: bed + side walls on the carrier foot, behind the carrier plate
    foot_top = floor_z + foot_t
    bed_z = a_bot - CR_BED_GAP
    wy0, wy1 = car_y1 - 0.01, a_y1 - CR_END_GAP
    hw = ADP_W/2 + CR_SIDE_CLR
    cradle = B(ax_x-hw-CR_WALL_T, ax_x+hw+CR_WALL_T, wy0, wy1, floor_z, bed_z + CR_WALL_H)
    car = U(car, cradle)
    env = B(ax_x-hw, ax_x+hw, car_y0-1, a_y1+1, bed_z, a_top+0.5)        # adapter slides in along +Y
    om_z0 = max(a_zc - OM_H/2 - 0.3, floor_z + FOOT_KEEP)
    boot = B(ax_x-OM_W/2-0.3, ax_x+OM_W/2+0.3, a_y1-0.2, foot_y1+1, om_z0, a_top+3)
    car = D(car, env, boot)
    # front plate relief for the elbow
    rel = B(ax_x-ADP_W/2-PLATE_RELIEF_MARGIN, ax_x+ADP_W/2+PLATE_RELIEF_MARGIN, plate_back-PLATE_RELIEF, plate_back+1.0,
            a_bot-PLATE_RELIEF_MARGIN, min(a_top+ADP_COLLAR, mod_zmin)-0.05)
    newLED = D(newLED, rel); newPlain = D(newPlain, rel)
    # back wall: boot pocket on the socket axis, cord slot open to the bottom
    loc,_,_ = body.ray.intersects_location([[ax_x,a_y1,a_zc]],[[0,1,0]])
    back_in = np.sort(loc[:,1])[0]
    pocket = B(ax_x-OM_W/2, ax_x+OM_W/2, back_in-0.5, back_in+OM_POCKET_D, a_zc-OM_H/2, a_zc+OM_H/2)
    slot = U(B(ax_x-CORD_SLOT/2, ax_x+CORD_SLOT/2, back_in-0.5, body.bounds[1][1]+2, body.bounds[0][2]-2, a_zc),
             Cy(ax_x, a_zc, back_in-0.5, body.bounds[1][1]+2, CORD_SLOT))
    body = D(body, pocket, slot)
    boot_len_room = back_in + OM_POCKET_D - a_y1
    adp_full = U(adp, adp_plug)
    ug = dict(axis=[ax_x,ax_y], adapter_z=[a_bot,a_top], adapter_y=[a_y0,a_y1], socket_zc=a_zc,
              below_board=mod_zmin-floor_z, stack_below_pcb=pcb_z-a_bot, floor_to_adapter=a_bot-floor_z,
              bed_z=bed_z, foot_top=foot_top, elbow_to_plate=a_y0-plate_back, back_wall_inner_y=back_in,
              socket_to_back_wall=back_in-a_y1, boot_len_room=boot_len_room, plate_relief=PLATE_RELIEF,
              cradle_walls_y=[wy0,wy1], boot_relief_z0=om_z0)
    adp.export(f"{OUT}/ugreen_adapter_ref_asm.stl"); adp_full.export(f"{OUT}/ugreen_adapter_full_ref_asm.stl")
    adp_plug.export(f"{OUT}/ugreen_plug_ref_asm.stl")
    om = U(B(ax_x-6.0, ax_x+6.0, a_y1+0.3, a_y1+0.3+OM_MAX_L, a_zc-4.0, a_zc+4.0),
           Cy(ax_x, a_zc, a_y1+OM_MAX_L, body.bounds[1][1]+6, 4.0))
    om.export(f"{OUT}/cable_boot_ref_asm.stl")

# --- 4. front plate screws (CCOS-9). The original design has no plate fastener: the plate only hooks
# under the body nose and falls forward. Two horizontal M2 screws fix the leg to the body base.
def ray_y(m,x,z):
    loc,_,_ = m.ray.intersects_location([[x,-100,z]],[[0,1,0]])
    return np.sort(loc[:,1])
ps=[]
for sx in (-1,1):
    px, pz = x0 + sx*PS_DX*S, PS_Z*S
    hits = ray_y(platePlain,px,pz); leg_f, leg_b = hits[0], hits[1]
    body_f = ray_y(body,px,pz)[0]
    seat_y = max(ray_y(platePlain,px,pz-PS_SPOT_D/2)[0], ray_y(platePlain,px,pz+PS_SPOT_D/2)[0])
    pad  = D(Cy(px,pz,leg_b-1.0,body_f+1.0,PS_PAD_D), body)          # fills the gap exactly to the body face
    hole = Cy(px,pz,leg_f-5,body_f+0.5,PS_CLR_D)
    spot = Cy(px,pz,leg_f-5,seat_y,PS_SPOT_D)
    newLED  = D(U(newLED,pad),hole,spot); newPlain = D(U(newPlain,pad),hole,spot)
    pilot = U(Cy(px,pz,body_f-1,body_f+PS_PILOT_L,PS_PILOT_D), Cy(px,pz,body_f-1,body_f+0.4,2.2))  # 0.3 lead-in
    body = D(body, pilot)
    ps.append(dict(x=px,z=pz,leg_front=leg_f,leg_back=leg_b,body_face=body_f,gap=body_f-leg_b,
                   seat_y=seat_y,leg_under_head=body_f-seat_y,pilot_end=body_f+PS_PILOT_L))


# --- BOOT / PWR plungers through the ceiling (board side buttons face world +Z in the landscape mount) ---
btn={}
if BUTTONS:
    # Source: Waveshare 3D STEP (board_1_69.stl): three identical TS24CA side-push tact switches on the +X board edge,
    # actuator nub 2.0 (along board Y) x 1.0 (along board Z) mm, nub face at xb=14.478, nub centre zb=-2.14.
    # Verified on Eric's board: PWR at the -Y end, BOOT in the middle, RST at the +Y end.
    NUB_XB, NUB_ZB = 14.478, -2.14
    BTN_YB = dict(PWR=-9.758, BOOT=-0.846, RST=8.065)  # verified on the real board: PWR and RST swapped vs the first reading
    AX_DY    = 0.5      # axis shifted this far from the nub centre toward the back (keeps the pocket off the front face)
    STEM_D, HOLE_D = 3.6, 3.9       # 0.3 diametral guide clearance
    FL_D, FL_T, CONE_H = 5.6, 0.5, 1.0   # flange dia, flat band, 45 deg cone (print-friendly)
    POCKET_D = 6.0
    TIP_LEN  = 1.5      # stem below the flange
    GAP      = 0.9      # tip to nub when the flange is against the hole edge
    PRESS    = 0.4      # assumed switch travel + margin
    PROUD    = dict(BOOT=1.0, PWR=-0.5)   # stem top relative to case top, resting on the switch
    COLLAR_R = 2.75
    top_z = 64.53
    sh = {}
    cutters=[]; adds=[]
    for nm in ("BOOT","PWR"):
        wx,wy,wz = b2w(NUB_XB, BTN_YB[nm], NUB_ZB); wy += AX_DY
        tip = wz + GAP
        fl_bot = tip + TIP_LEN
        cone_top = fl_bot + FL_T + CONE_H
        pt = cone_top - (HOLE_D-STEM_D)/2           # pocket top: cone reaches the hole radius here
        top = top_z + PROUD[nm] + GAP
        sh[nm]=dict(x=wx,y=wy,nub_z=wz,tip=tip,fl_bot=fl_bot,pocket_top=pt,top_up=top)
        cutters += [Cz(wx,wy,pt-0.0,top_z+2,HOLE_D), Cz(wx,wy,58.0,pt,POCKET_D)]
        if nm=="PWR": adds.append(Cz(wx,wy,62.0,top_z,2*COLLAR_R))
    # PWR collar fills the vent groove edge that the hole would otherwise open into
    body = U(body,*adds)
    body = D(body,*cutters)
    def plunger(d):
        r=STEM_D/2; R=FL_D/2
        prof=[(0,0),(r-0.3,0),(r,0.3),(r,TIP_LEN),(R,TIP_LEN),(R,TIP_LEN+FL_T),(r,TIP_LEN+FL_T+CONE_H),(r,d['top_up']-d['tip']-0.3),(r-0.3,d['top_up']-d['tip']),(0,d['top_up']-d['tip'])]
        # tip end chamfer 0.3 and knob-end chamfer 0.3 (bed side when printed)
        pts=np.array(prof,float)
        from trimesh.creation import revolve
        m=revolve(pts,sections=64) if False else None
        import shapely.geometry as sg
        # build by stacking solids (robust booleans)
        parts=[]
        L=d['top_up']-d['tip']
        parts.append(tcyl(radius=r,height=L-0.3-0.3,sections=64,transform=trimesh.transformations.translation_matrix([0,0,L/2])))
        cone=lambda r0,r1,h,z0: trimesh.creation.cone(radius=1,height=1) # placeholder
        def frustum(r0,r1,z0,z1):
            n=64; a=np.linspace(0,2*np.pi,n,endpoint=False)
            V=np.vstack([np.c_[r0*np.cos(a),r0*np.sin(a),np.full(n,z0)],np.c_[r1*np.cos(a),r1*np.sin(a),np.full(n,z1)],[[0,0,z0],[0,0,z1]]])
            F=[]
            for i in range(n):
                j=(i+1)%n
                F+= [[i,j,n+j],[i,n+j,n+i],[2*n,j,i],[2*n+1,n+i,n+j]]
            m=trimesh.Trimesh(V,F); m.fix_normals(); return m
        parts += [frustum(r-0.3,r,0,0.3), frustum(r,r-0.3,L-0.3,L), tcyl(radius=R,height=FL_T,sections=64,transform=trimesh.transformations.translation_matrix([0,0,TIP_LEN+FL_T/2])),
                  frustum(R,r,TIP_LEN+FL_T,TIP_LEN+FL_T+CONE_H)]
        m=trimesh.boolean.union(parts,engine="manifold")
        m.apply_translation([d['x'],d['y'],d['tip']])
        return m
    plg={nm:plunger(sh[nm]) for nm in sh}
    for nm,m in plg.items(): m.export(f"{OUT}/Plunger_{nm}_asm.stl")
    btn=dict(params=dict(STEM_D=STEM_D,HOLE_D=HOLE_D,FL_D=FL_D,POCKET_D=POCKET_D,TIP_LEN=TIP_LEN,GAP=GAP,PRESS=PRESS,PROUD=PROUD,AX_DY=AX_DY,COLLAR_R=COLLAR_R),**sh)

# --- export (assembly frame) ---
for n,m in [("Mac_Mini_grokface",body),("Front_Plate_grokface_plain",newPlain),("Front_Plate_grokface_LED",newLED),("Carrier_grokface_169",car),("board_ref",board)]:
    m.export(f"{OUT}/{n}_asm.stl")
info=dict(S=S, zc=zc, x0=x0, ty=ty, standoff_y=standoff_y, car_y=[car_y0,car_y1], foot_y1=foot_y1, screw=[scr_x,scr_y,under_z],
          aperture=[apW,apH], mods=mods, body_ext=body.extents.tolist(), body_bounds=body.bounds.tolist(),
          plate_bounds=newPlain.bounds.tolist(), car_ext=car.extents.tolist(), mod_x=[mod_xmin,mod_xmax], mod_z=[mod_zmin,mod_zmax],
          cav=[cav_x0,cav_x1,floor_z,ceil_z], relief_x1=relief_x1, wall_outer_x1=50.08*S, board_yback=board_yback,
          below_board=mod_zmin-floor_z, watertight={n:m.is_watertight for n,m in [("body",body),("plain",newPlain),("led",newLED),("car",car)]})
info['ugreen']=ug; info['buttons']=btn; info['plate_screws']=ps
json.dump(info,open(f"{OUT}/info.json","w"),indent=1); print(json.dumps(info,indent=1))
# --- print-oriented copies (same orientation as the s145 release) ---
os.makedirs(f"{OUT}/print", exist_ok=True)
tag = f"s{int(round(S*100))}" + ("_ugreen" if UGREEN else "") + ("_buttons" if BUTTONS else "")
PRINT_R = {"Mac_Mini_grokface":np.eye(3),"Carrier_grokface_169":np.eye(3),
           "Front_Plate_grokface_plain":np.array([[1,0,0],[0,0,1],[0,-1,0]],float),"Front_Plate_grokface_LED":np.array([[1,0,0],[0,0,1],[0,-1,0]],float)}
for n,m in [("Mac_Mini_grokface",body),("Front_Plate_grokface_plain",newPlain),("Front_Plate_grokface_LED",newLED),("Carrier_grokface_169",car)]:
    q=m.copy(); T=np.eye(4); T[:3,:3]=PRINT_R[n]; q.apply_transform(T)
    c=(q.bounds[0]+q.bounds[1])/2; q.apply_translation([-c[0],-c[1],-q.bounds[0][2]]); q.export(f"{OUT}/print/{n}_{tag}.stl")

if BUTTONS:
    for nm,m in plg.items():
        q=m.copy(); q.apply_translation([-sh[nm]['x'],-sh[nm]['y'],-sh[nm]['tip']])
        T=np.eye(4); T[:3,:3]=np.array([[1,0,0],[0,-1,0],[0,0,-1]],float); q.apply_transform(T)   # knob end on the bed, tip up
        q.apply_translation([0,0,-q.bounds[0][2]]); q.export(f"{OUT}/print/Plunger_{nm}_{tag}.stl")
