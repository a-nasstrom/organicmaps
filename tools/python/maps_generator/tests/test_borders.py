import os
import tempfile
import unittest

from maps_generator.generator.env import poly_rect
from maps_generator.generator.env import with_neighbours


class TestNeighbours(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        # A square of one degree by its south-west corner.
        for name, lon, lat in (("Home", 10, 45), ("Touching", 11, 45), ("Near", 10, 46.4), ("Far", 10, 46.6)):
            points = [(lon, lat), (lon + 1, lat), (lon + 1, lat + 1), (lon, lat + 1)]
            with open(os.path.join(self.dir.name, f"{name}.poly"), "w") as f:
                f.write(f"{name}\n1\n" + "".join(f"\t{x}\t{y}\n" for x, y in points) + "END\nEND\n")

    def test_rect(self):
        self.assertEqual(poly_rect(os.path.join(self.dir.name, "Home.poly")), (10, 45, 11, 46))

    def test_neighbours(self):
        self.assertEqual(with_neighbours(self.dir.name, ["Home.poly"]), ["Home.poly", "Near.poly", "Touching.poly"])

    def test_no_maps(self):
        self.assertEqual(with_neighbours(self.dir.name, []), [])


if __name__ == "__main__":
    unittest.main()
