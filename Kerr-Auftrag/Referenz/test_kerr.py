"""Reproduce the 36 FP64 rays. Run with python -m unittest -v."""
from pathlib import Path
import math
import json
import unittest
from verify import solve, isco

class Kerr(unittest.TestCase):
    def test_rays(self):
        points = json.loads(Path(__file__).with_name("referenz.json").read_text())
        self.assertEqual(len(points), 36)
        for ref in points:
            x, y = ref['x'], ref['y']
            with self.subTest(x=x, y=y):
                actual = solve(x, y)
                self.assertEqual(ref['kind'], actual['kind'])
                if actual['kind'] == "disk":
                    for field in ("r", "phi", "g", "dt"):
                        self.assertAlmostEqual(ref[field],actual[field],delta=1e-7,msg=field)
    def test_isco(self):
        self.assertEqual(isco(0.), 6.)
        self.assertAlmostEqual(isco(.94), 2.0235931047, places=8)
    def test_schwarzschild(self):
        # The analytic radius lies between the two pixel centers.
        radius = 270 * math.sqrt(3) * math.tan(math.asin(3*math.sqrt(2.7)/20))
        self.assertAlmostEqual(radius,118.93424795535,places=7)
        for x in (360,361,598,599):
            with self.subTest(x=x):
                # Empty-scene classification from the radial impact parameter.
                d=math.hypot(x+.5-480,.5)
                beta=math.atan(d/(270*math.sqrt(3)))
                b=20*math.sin(beta)/math.sqrt(.9)
                self.assertEqual(b<3*math.sqrt(3), d<radius)
    def test_third_intersection(self):
        ray=solve(419,255,aux=True)
        self.assertEqual(ray['order'],2)
        self.assertGreater(ray['dt'],72.)

if __name__=="__main__":
    unittest.main()
