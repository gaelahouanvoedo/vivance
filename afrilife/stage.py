"""Studio 3D du menu : estrade lumineuse, fond dégradé, halos flottants, personnage animé."""
import math

from direct.actor.Actor import Actor
from panda3d.core import AmbientLight, DirectionalLight, Filename, TransparencyAttrib

from afrilife import config
from afrilife.geometry import rgba, ring, wall
from afrilife.render_fix import prepare_model

STAGE_TOP = 0.14
STAGE_RADIUS = 1.5
# Cadrages de caméra : (décalage x, distance, hauteur, hauteur visée)
FRAMINGS = {"menu": (0.0, 6.6, 1.35, 0.92), "cas": (0.62, 4.9, 1.3, 0.98)}


class Stage:
    def __init__(self, app, theme):
        self.app = app
        self.theme = theme
        self.root = app.render.attachNewNode("stage")
        self.orbit = True
        self.framing = "menu"
        self.halos = []
        self._build_studio()
        self._build_platform()
        self._build_lights()
        self.hero = self._load_hero()
        app.camLens.setFov(38)
        app.camLens.setNearFar(0.1, 100)
        app.taskMgr.add(self._animate, "stage-animate")

    # ---------- décor ----------
    def _build_studio(self):
        t = self.theme
        unlit = self.root.attachNewNode("unlit")
        unlit.setLightOff()
        unlit.setTransparency(TransparencyAttrib.MAlpha)

        wall(18, [(-1, rgba(t["backdrop_bottom"])), (3, rgba(t["backdrop_mid"])),
                  (12, rgba(t["backdrop_top"]))], name="backdrop").reparentTo(unlit)
        ring(0, 18, rgba(t["floor_center"]), rgba(t["floor_edge"]), name="floor").reparentTo(unlit)
        pool = ring(0, 3.8, rgba(t["glow"], 0.22), rgba(t["glow"], 0.0), name="pool")
        pool.setZ(0.005)
        pool.reparentTo(unlit)

        # Deux grands cercles fins derrière le personnage : un cadre moderne et lumineux.
        for radius, width, color, alpha in ((1.3, 0.02, "accent", 0.85), (1.42, 0.01, "glow", 0.45)):
            halo = ring(radius - width, radius, rgba(t[color], alpha), name="halo")
            halo.setPos(0, 3.2, 1.45)
            halo.setP(90)
            halo.reparentTo(unlit)
            self.halos.append(halo)

    def _build_platform(self):
        t = self.theme
        platform = self.root.attachNewNode("platform")
        platform.setLightOff()
        platform.setTransparency(TransparencyAttrib.MAlpha)
        wall(STAGE_RADIUS, [(0, rgba(t["stage_edge"])), (STAGE_TOP, rgba(t["stage_side"]))],
             name="side").reparentTo(platform)
        top = ring(0, STAGE_RADIUS - 0.08, rgba(t["stage_top"]), rgba(t["stage_edge"]), name="top")
        top.setZ(STAGE_TOP)
        top.reparentTo(platform)
        rim = ring(STAGE_RADIUS - 0.08, STAGE_RADIUS, rgba(t["accent"]), name="rim")
        rim.setZ(STAGE_TOP + 0.001)
        rim.reparentTo(platform)
        for r_in, r_out, color in ((1.30, 1.315, "red"), (1.25, 1.265, "green")):  # filets de la charte
            line = ring(r_in, r_out, rgba(t[color], 0.9), name="line")
            line.setZ(STAGE_TOP + 0.001)
            line.reparentTo(platform)
        glow = ring(STAGE_RADIUS, STAGE_RADIUS + 0.9, rgba(t["glow"], 0.35), rgba(t["glow"], 0.0))
        glow.setZ(0.01)
        glow.reparentTo(platform)

    def _build_lights(self):
        lights = [
            (AmbientLight("ambient"), (0.48, 0.47, 0.56), None),
            (DirectionalLight("key"), (1.25, 1.17, 1.08), (25, -25, 0)),
            (DirectionalLight("rim"), (0.75, 0.62, 1.25), (200, -15, 0)),
            (DirectionalLight("fill"), (0.45, 0.28, 0.22), (-60, -10, 0)),
        ]
        for light, color, hpr in lights:
            light.setColor((*color, 1))
            np = self.root.attachNewNode(light)
            if hpr:
                np.setHpr(*hpr)
            self.root.setLight(np)
        self.app.render.setShaderAuto()

    def _load_hero(self):
        hero = Actor(Filename.fromOsSpecific(str(config.HERO_MODEL)).getFullpath())
        hero.reparentTo(self.root)
        hero.setZ(STAGE_TOP)
        prepare_model(hero)
        anims = hero.getAnimNames()
        if anims:
            hero.loop(anims[0])
        return hero

    # ---------- animation ----------
    def _animate(self, task):
        t = task.time
        angle = math.radians(math.sin(t * 0.15) * 12) if self.orbit else 0.0
        dx, dist, height, look_z = FRAMINGS[self.framing]
        self.app.camera.setPos(dx + math.sin(angle) * dist, -math.cos(angle) * dist, height)
        self.app.camera.lookAt(dx, 0, look_z)
        for i, halo in enumerate(self.halos):  # légère respiration des cercles lumineux
            halo.setAlphaScale(0.75 + 0.25 * math.sin(t * 1.2 + i * 1.5))
        return task.cont
