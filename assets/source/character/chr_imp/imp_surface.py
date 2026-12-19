"""Ash skin, dried vascular networks and fresh ink."""
import numpy as np
from creature_surface import smooth, field, fissures, sheet


def shade(a):
    x,y,z = a.p.T
    u = abs(x)
    f = field(a.p,24)
    grain = field(a.p,90)
    a.rgb[:] = (.56,.523,.495)
    a.rgb *= (1 + .115*f + .075*grain - .44*a.cavity)[:,None]
    a.layer(.25*smooth(.12,.49,abs(f+grain*.36)),(.43,.285,.28))
    lines = fissures(a.p,8.8)
    mask = smooth(-.1,.38,field(a.p,13)+grain*.19)
    veins = mask * (1-smooth(.002,.047,lines))
    a.layer(mask*.25*(1-smooth(.03,.13,lines)),(.32,.08,.096))
    a.layer(veins*.72,(.17,.055,.05))
    a.relief -= .54*veins
    a.rough += .07*grain
    # Orbital bruising, temple, fingertips, desiccated lips.
    bruising = np.exp(-((u-.044)/.043)**2-((z-1.656)/.029)**2)
    a.layer(bruising*smooth(.088,.13,-y),(.078,.024,.032))
    a.layer(smooth(.065,.102,u)*smooth(1.59,1.63,z)*.51,(.31,.148,.137))
    a.layer(.57*smooth(.33,.4,u)*(1-smooth(.8,.98,z)),(.275,.126,.136))
    a.layer(.75*smooth(.095,.12,-y)*smooth(1.45,1.58,z)*(1-smooth(1.594,1.625,z)),(.22,.085,.071))
    seam = np.abs(u-.075-.009*np.sin(z*68)-.01*grain)
    bleed = (1-smooth(.001,.012,seam))*smooth(.031,.081,-y)*smooth(.94,1,z)*(1-smooth(1.2,1.28,z))
    a.layer(bleed,(.023,.014,.026))
    a.rough *= 1-.86*bleed
    # Transfer painted tendon and rib detail from the two orthographic studies.
    # Register the brow, collarbone, knee and ankle separately from the extremities.
    row = np.interp(z,[0,.126,.539,.94,1.07,1.25,1.42,1.5,1.66,1.8],
                      [1380,1280,1010,741,654,509,371,290,220,120])
    centre = np.where(y>0,2175,512)
    col = centre + x*np.interp(z,[0,.54,.93,1.42,1.56,1.8],[725,762,725,700,720,720])
    pigment = sheet('imp',col,row)
    mask = (1-smooth(.16,.23,u)) * smooth(.022,.071,abs(y))
    mask *= 1-smooth(1.48,1.55,z)*(1-smooth(1.595,1.61,z))*(y<0)
    # The long limbs face the sheet on both sides. Avoid stamping the arm on the ribcage.
    arms = smooth(.18,.24,u)*smooth(.71,.85,z)
    mask += arms*smooth(.018,.049,abs(y - .023*np.sin((z-1.10)*9)))
    mask = np.minimum(mask,1)
    mask *= 1-.7*smooth(1.54,1.61,z)*(1-smooth(.071,.13,-y))*(y<0)
    mask *= smooth(.075,.25,pigment[:,0])
    a.rgb *= 1 + mask[:,None] * np.clip((pigment-.59)*1.62,-.75,.43)
    a.relief += mask*(pigment.mean(1)-.5)*.8
    a.part('sockets',(.115,.046,.048),.52)
    a.part('eyes',(.65,.7,.62),.19,(.23,.26,.19))
    a.part('nostril',(.05,.022,.02),.7)
    a.part('jaw',(.45,.35,.318),.57)
    jaw = (a.tags==a.names['jaw'])
    a.rgb[jaw] *= (.7 + .25*grain[jaw] + .23*f[jaw])[:,None]
    a.part('throat',(.057,.013,.024),.65)
    a.part('jaw_tongue',(.18,.044,.058),.27)
    for tag in ('teeth','jaw_teeth'):
        a.part(tag,(.668,.546,.423),.45)
    for tag in ('horns','talons'):
        a.part(tag,(.196,.148,.125),.43)
    horn = a.tags == a.names['horns']
    a.rgb[horn] *= (1+.26*np.sin((z[horn]+.45*u[horn])*750))[:,None]
    for tag in ('ink','jaw_ink'):
        a.part(tag,(.014,.016,.026),.115)
