#!/usr/bin/env python3
"""Discrete harmonic reconstruction: residual, constraints and boundary behavior."""
import sys
from pathlib import Path
import unittest
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import diffusion_curves as dc
import diffusion_harmonic as dh

def line(x,left,right):
    return {"points":[[x,0],[x,1/3],[x,2/3],[x,1]],
            "left":[left,left],"right":[right,right]}
def doc(*curves,aspect=2):
    return {"version":1,"aspect":aspect,"curves":list(curves)}

class Harmonic(unittest.TestCase):
    def test_linear_solution(self):
        # Grid with known closed-form discrete solution between fixed columns.
        fixed=np.zeros((16,32),bool);fixed[:,3]=True;fixed[:,28]=True
        colors=np.zeros((16,32,3));colors[:,28]=[1,.5,.25]
        field,stats=dh.solve(fixed,colors,tolerance=1e-9)
        expected=np.clip((np.arange(32)-3)/25,0,1)
        np.testing.assert_allclose(field[:,:,0],np.broadcast_to(expected,(16,32)),atol=2e-6)
        np.testing.assert_array_equal(field[fixed],colors[fixed])
        self.assertLessEqual(stats["residual"],1e-9)
    def test_two_sided_colors(self):
        d=doc(line(.5,[1,0,0],[0,0,1]))
        img,stats=dh.render(d,64,32)
        self.assertGreater(img[16,8,0],253)
        self.assertGreater(img[16,56,2],253)
        self.assertLess(img[16,8,2],2)
        self.assertGreater(stats["fixed"],0)
    def test_constant(self):
        d=doc(line(.5,[.2,.4,.6],[.2,.4,.6]))
        image,stats=dh.render(d,64,32)
        self.assertTrue(np.all(image==[51,102,153]))
        self.assertEqual(stats["iterations"],0)
    def test_fit_and_bent(self):
        d=doc(line(.5,[1,0,0],[0,0,1]),aspect=1)
        d["curves"][0]["points"][1]=[.2,.3]
        d["curves"][0]["points"][2]=[.8,.7]
        a,stats=dh.render(d,96,48)
        self.assertTrue(np.all(a[:,:24]==0))
        self.assertTrue(np.all(a[:,72:]==0))
        self.assertGreater(a[24,30,0],220)
        self.assertGreater(a[24,66,2],220)
        self.assertLessEqual(stats["residual"],dh.DEFAULT_TOLERANCE)
    def test_nonconvergence_and_limits(self):
        fixed=np.zeros((16,32),bool);fixed[:,3]=True;fixed[:,28]=True
        colors=np.zeros((16,32,3));colors[:,28]=1
        with self.assertRaisesRegex(ValueError,"converge"):
            dh.solve(fixed,colors,tolerance=1e-12,max_iterations=1)
        with self.assertRaises(ValueError):dh.solve(np.zeros_like(fixed),colors)
        with self.assertRaises(ValueError):dh.render(doc(line(.5,[1,0,0],[0,0,1])),4096,4096)
    def test_cli_png_and_rejected_output(self):
        import tempfile,json,subprocess
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);src=root/"art.json";out=root/"art.png"
            src.write_text(json.dumps(doc(line(.5,[1,0,0],[0,0,1]))))
            command=[sys.executable,dc.__file__,"render",str(src),str(out),"--method","harmonic","--width","64","--height","32"]
            result=subprocess.run(command,capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)
            self.assertLessEqual(json.loads(result.stderr)["residual"],dh.DEFAULT_TOLERANCE)
            self.assertTrue(out.is_file())
            original=out.read_bytes()
            self.assertNotEqual(subprocess.run(command,capture_output=True).returncode,0)
            self.assertEqual(out.read_bytes(),original)
            src.write_text(json.dumps(doc(line(.25,[1,0,0],[0,1,0]),line(.75,[0,0,1],[1,1,0]))))
            rejected=root/"rejected.png"
            command[4]=str(rejected)
            result=subprocess.run(command+["--max-iterations","1","--tolerance","1e-12"],capture_output=True,text=True)
            self.assertNotEqual(result.returncode,0)
            self.assertIn("converge",result.stderr)
            self.assertFalse(rejected.exists())
    def test_gpu_export_contract(self):
        import diffusion_gpu as dg
        d=doc(line(.5,[1,0,0],[0,0,1]))
        shader=dg.effect(d,32)
        self.assertEqual(shader,dg.effect(d,32))
        self.assertIn("hs_pass_state_format = 2",shader)
        self.assertIn("hs_pass_state_previous",shader)
        self.assertIn("hs_pass_convergence_previous",shader)
        self.assertIn("hs_pass_convergence_width = 1",shader)
        self.assertIn("hs_pass_convergence_height = 1",shader)
        self.assertIn("hs_pass_residual_width = 4",shader)
        self.assertIn("hs_pass_residual_height = 2",shader)
        self.assertIn("hs_pass_residual_last_use = 6",shader)
        self.assertIn("hs_pass_residual.Load",shader)
        odd=dg.effect(d,37)
        self.assertIn("hs_pass_residual_width = 5",odd)
        self.assertIn("hs_pass_residual_height = 3",odd)

        self.assertIn("uniform float convergence_tolerance",shader)
        self.assertIn("uniform float auto_stop",shader)

        self.assertIn("hs_pass_seed_bake = 1",shader)
        self.assertIn("hs_graph_frame",shader)
        self.assertEqual(shader.count("technique Pass_"),7)
        self.assertEqual(dg.grid_size(d,32),(32,16))
        with self.assertRaises(ValueError):dg.effect(d,65)
        import tempfile,json,subprocess
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);src=root/"art.json";out=root/"filter.effect"
            src.write_text(json.dumps(d))
            cmd=[sys.executable,dc.__file__,"export-gpu",str(src),str(out),"--grid", "32"]
            result=subprocess.run(cmd,capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)
            self.assertEqual(out.read_text(),shader)
            self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0)

    def test_dense_gpu_seed_compaction(self):
        import diffusion_gpu as dg
        d=doc(*(line((i+.5)/32,[i/32,.2,.8],[.8,.5,1-i/32]) for i in range(32)),aspect=1)
        fixed,colors=dh.rasterize(d,64,64)
        self.assertTrue(fixed.all())
        shader=dg.effect(d,64)
        self.assertLess(len(shader),20000)
        self.assertEqual(shader,dg.effect(d,64))

    def test_dense_gradient_gpu_seed(self):
        import diffusion_gpu as dg
        curves=[]
        for i in range(32):
            c=line((i+.5)/32,[i/32,.2,.8],[.8,.5,1-i/32])
            c["left"][1]=[.1,.9,(i+.5)/32]
            c["right"][1]=[.3,(i+.5)/32,.1]
            curves.append(c)
        d=doc(*curves,aspect=1)
        shader=dg.effect(d,64)
        self.assertLess(len(shader),24000)
        self.assertEqual(shader,dg.effect(d,64))
        self.assertIn("lerp(",shader)

    def test_gpu_seed_budget(self):
        import diffusion_gpu as dg
        rng=np.random.default_rng(73)
        d=doc(*({"points":rng.random((4,2)).tolist(),
                 "left":rng.random((2,3)).tolist(),
                 "right":rng.random((2,3)).tolist()}
                for _ in range(32)),aspect=1)
        with self.assertRaisesRegex(ValueError,"reduce.*grid"):
            dg.effect(d,64)
        self.assertLess(len(dg.effect(d,16)),dg.MAX_EFFECT_BYTES)

    def test_texture_bundle_dense_random(self):
        import diffusion_gpu as dg
        import tempfile,subprocess,json
        from PIL import Image
        rng=np.random.default_rng(73)
        d=doc(*({"points":rng.random((4,2)).tolist(),
                 "left":rng.random((2,3)).tolist(),
                 "right":rng.random((2,3)).tolist()}
                for _ in range(32)),aspect=1)
        fixed,colors=dh.rasterize(d,64,64)
        shader,atlas=dg.texture_effect(d,64)
        self.assertLess(len(shader),16000)
        self.assertEqual(shader.count("technique Pass_"),7)
        self.assertNotIn("hs_pass_seed_bake",shader)
        self.assertIn("constraint_atlas_resolution",shader)
        self.assertEqual(atlas.shape,(65,192,3))
        self.assertEqual(atlas.dtype,np.uint8)
        np.testing.assert_array_equal(atlas[:64,128:,0]>127,fixed)
        decoded=(atlas[:64,:64].astype(np.uint32)*256+atlas[:64,64:128])/65535
        np.testing.assert_allclose(decoded[fixed],colors[fixed],atol=.5/65535+1e-12)
        np.testing.assert_allclose(decoded[~fixed],np.broadcast_to(colors[fixed].mean(axis=0),decoded[~fixed].shape),atol=.5/65535+1e-12)
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);source=root/"art.json";dest=root/"bundle"
            source.write_text(json.dumps(d))
            cmd=[sys.executable,dc.__file__,"export-gpu-texture",str(source),str(dest),"--grid","64"]
            result=subprocess.run(cmd,capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)
            self.assertEqual((dest/"filter.harmonic.effect").read_text(),shader)
            np.testing.assert_array_equal(np.array(Image.open(dest/"constraints.png")),atlas)
            self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0)

    def test_update_texture_bundle(self):
        import diffusion_gpu as dg
        import tempfile
        from PIL import Image
        d=doc(line(.5,[1,0,0],[0,0,1]),aspect=1)
        with tempfile.TemporaryDirectory() as tmp:
            bundle=Path(tmp)/"bundle"
            dg.export_texture(d,bundle,32)
            effect=bundle/"filter.harmonic.effect"
            png=bundle/"constraints.png"
            old_shader=effect.read_bytes()
            old_png=png.read_bytes()
            d["curves"][0]["left"]=[[0,1,0],[0,1,0]]
            dg.update_texture(d,bundle,32)
            self.assertEqual(old_shader,effect.read_bytes())
            self.assertNotEqual(old_png,png.read_bytes())
            np.testing.assert_array_equal(np.array(Image.open(png)),dg.texture_effect(d,32)[1])
            saved=png.read_bytes()
            with self.assertRaisesRegex(ValueError,"grid or aspect"):
                dg.update_texture(d,bundle,48)
            self.assertEqual(saved,png.read_bytes())
            self.assertEqual(old_shader,effect.read_bytes())
            effect.write_text("unrelated")
            with self.assertRaises(ValueError):dg.update_texture(d,bundle,32)
            self.assertEqual(saved,png.read_bytes())

    def test_cancel(self):
        fixed=np.zeros((16,32),bool);fixed[:,3]=True;fixed[:,28]=True
        colors=np.zeros((16,32,3));colors[:,28]=1
        with self.assertRaisesRegex(ValueError,"cancelled"):
            dh.solve(fixed,colors,cancel=lambda:True)
    def test_fixed_colors_and_residual_independent(self):
        d=doc(line(.25,[1,0,0],[0,1,0]),line(.75,[0,0,1],[1,1,0]))
        fixed,colors=dh.rasterize(d,80,40)
        x,stats=dh.solve(fixed,colors,tolerance=1e-8)
        np.testing.assert_array_equal(x[fixed],colors[fixed])
        self.assertTrue(np.isfinite(x).all())
        self.assertGreaterEqual(x.min(),-1e-6);self.assertLessEqual(x.max(),1+1e-6)
        # Independently evaluate the no-flux five-point stencil.
        z=np.pad(x,((1,1),(1,1),(0,0)),mode="edge")
        delta=4*x-z[1:-1,:-2]-z[1:-1,2:]-z[:-2,1:-1]-z[2:,1:-1]
        self.assertLess(np.max(np.abs(delta[~fixed])),5e-8)

if __name__=="__main__":unittest.main()
