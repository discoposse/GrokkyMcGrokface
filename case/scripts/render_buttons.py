import trimesh,numpy as np,json,matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon
d="out/s145_ugreen_buttons"; info=json.load(open(f"{d}/info.json")); bt=info['buttons']; P=bt['params']
L=lambda n: trimesh.load(f"{d}/{n}_asm.stl")
body,car,plate,board=L("Mac_Mini_grokface"),L("Carrier_grokface_169"),L("Front_Plate_grokface_plain"),L("board_ref")
plg={n:L(f"Plunger_{n}") for n in ("BOOT","PWR")}
def sec(ax,m,origin,normal,proj,color,lw=1.0,fill=None):
    s=m.section(normal,origin)
    if s is None: return
    for e in s.discrete:
        ax.plot(e[:,proj[0]],e[:,proj[1]],color=color,lw=lw)
# 1. section through each plunger (plane y = axis y, looking along y): x horizontal, z vertical
fig,axs=plt.subplots(1,2,figsize=(15,7))
ay=bt['BOOT']['y']
for ax,(nm,xr) in zip(axs,[("PWR",(bt["PWR"]["x"]-7.5,bt["PWR"]["x"]+7.5)),("BOOT",(bt["BOOT"]["x"]-7.5,bt["BOOT"]["x"]+7.5))]):
    for m,c,lw in [(body,'#666',1.3),(plate,'#4466aa',1.0),(car,'#4a8a5a',1.0),(board,'#a65f3a',0.8)]: sec(ax,m,[0,ay,0],[0,1,0],(0,2),c,lw)
    p=plg[nm]
    for dz,col,lab in [(0,'#c07020','stop (flange on hole edge)'),(-P['GAP'],'#222','rest on switch'),(-P['GAP']-P['PRESS'],'#2a7a9a','fully pressed')]:
        s=p.copy(); s.apply_translation([0,0,dz]); sec(ax,s,[0,ay,0],[0,1,0],(0,2),col,1.6 if dz else 1.2)
        ax.plot([],[],color=col,label=lab)
    ax.axhline(64.53,color='#999',lw=.6,ls=':'); ax.text(xr[0]+.2,64.7,"case top 64.53",fontsize=8,color='#777')
    ax.set_xlim(*xr); ax.set_ylim(55.5,67.5); ax.set_aspect('equal'); ax.grid(alpha=.25); ax.legend(fontsize=8,loc='lower right')
    ax.set_title(f"{nm} plunger, section at y = {ay:.2f} (through the plunger axis)",fontsize=10); ax.set_xlabel("x (mm)"); ax.set_ylabel("z (mm)")
plt.tight_layout(); plt.savefig(f"{d}/preview_section_plungers_s145_ugreen_buttons.png",dpi=110); plt.close()
# 2. side section (plane x = BOOT axis, y horizontal) showing pocket vs front wall, carrier, board
fig,ax=plt.subplots(figsize=(9,7))
x=bt['BOOT']['x']
for m,c,lw in [(body,'#666',1.3),(plate,'#4466aa',1.0),(car,'#4a8a5a',1.0),(board,'#a65f3a',0.8),(plg['BOOT'],'#222',1.6)]: sec(ax,m,[x,0,0],[1,0,0],(1,2),c,lw)
ax.set_xlim(-24,-6); ax.set_ylim(54,67.5); ax.set_aspect('equal'); ax.grid(alpha=.25)
ax.set_title("BOOT, section at x = %.2f. Front plate left, carrier right, board brown, plunger black"%x,fontsize=10); ax.set_xlabel("y (mm), front to back"); ax.set_ylabel("z (mm)")
plt.tight_layout(); plt.savefig(f"{d}/preview_section_side_s145_ugreen_buttons.png",dpi=110); plt.close()
# 3. plan view of the case top with the plunger positions and the vent grooves
xs=np.arange(26,72,0.25); ys=np.arange(-18,10,0.25); X,Y=np.meshgrid(xs,ys)
o=np.c_[X.ravel(),Y.ravel(),np.full(X.size,80)]
loc,ir,_=body.ray.intersects_location(o,np.tile([0,0,-1],(len(o),1)))
Z=np.full(len(o),np.nan)
for l,i in zip(loc,ir):
    if np.isnan(Z[i]) or l[2]>Z[i]: Z[i]=l[2]
Z=Z.reshape(X.shape)
fig,ax=plt.subplots(figsize=(10,6.5)); ax.pcolormesh(X,Y,Z,shading='auto',cmap='Greys',vmin=62,vmax=65.5)
for nm,c in (("PWR",'#2a7a9a'),("BOOT",'#c07020')):
    s=bt[nm]; ax.add_patch(plt.Circle((s['x'],s['y']),P['HOLE_D']/2,fill=False,color=c,lw=1.5)); ax.add_patch(plt.Circle((s['x'],s['y']),P['POCKET_D']/2,fill=False,color=c,lw=1,ls='--'))
    ax.text(s['x'],s['y']+4.2,nm,ha='center',color=c,fontsize=10)
ax.set_aspect('equal'); ax.set_title("Top of the case. Solid ring: guide hole. Dashed ring: pocket under the ceiling that holds the flange.",fontsize=10)
ax.set_xlabel("x (mm), left to right facing the front"); ax.set_ylabel("y (mm), front at the bottom")
plt.tight_layout(); plt.savefig(f"{d}/preview_top_s145_ugreen_buttons.png",dpi=110); plt.close()
# 4. print layout
fig,ax=plt.subplots(1,2,figsize=(8,5))
for a,nm in zip(ax,("BOOT","PWR")):
    m=trimesh.load(f"{d}/print/Plunger_{nm}_s145_ugreen_buttons.stl"); s=m.section([0,1,0],[0,0,0])
    for e in s.discrete: a.plot(e[:,0],e[:,2],color='#222',lw=1.4)
    a.axhline(0,color='#999',lw=1); a.text(-2.7,-0.45,"bed",fontsize=8,color='#777')
    a.set_aspect('equal'); a.set_xlim(-4,4); a.set_ylim(-1,8.5); a.set_title(f"Plunger_{nm} as printed: knob on the bed, tip up",fontsize=9); a.grid(alpha=.25)
plt.tight_layout(); plt.savefig(f"{d}/preview_print_orientation_s145_ugreen_buttons.png",dpi=110); plt.close()
