"""Real native output test through libobs properties and a disposable sink."""
import array, os, subprocess, sys, time, uuid
probe,module,data=map(str,sys.argv[1:])
sink="hs_output_test_"+uuid.uuid4().hex[:12]
old=subprocess.check_output(["pactl","get-default-sink"],text=True).strip()
mid=subprocess.check_output(["pactl","load-module","module-null-sink","sink_name="+sink,"sink_properties=device.description=HyperShader-output-test"],text=True).strip()
rec=None
try:
    # Do not set or change default sink.
    rec=subprocess.Popen(["parec","--raw","--device="+sink+".monitor","--format=s16le","--rate=48000","--channels=2","--latency-msec=20"],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
    import threading
    buf=[]
    reader=threading.Thread(target=lambda:buf.append(rec.stdout.read()))
    reader.start()
    time.sleep(.3)
    run=subprocess.run(["xvfb-run","-a","timeout","35",probe,module,data,sink],capture_output=True,text=True,env={**os.environ,"LIBGL_ALWAYS_SOFTWARE":"1"})
    print(run.stdout[-12000:],run.stderr[-3000:])
    assert run.returncode==0,run.returncode
    time.sleep(.3)
    rec.terminate();rec.wait(timeout=5);reader.join(timeout=5)
    assert not reader.is_alive()
    assert run.stdout.count("OUTPUT_TEST_COMPLETED")==2,run.stdout
    assert run.stdout.count("OUTPUT_TEST_STARTED") in (3,4),run.stdout
    assert "Output test requires an explicit output" in run.stdout
    assert "Output test failed: selected output unavailable or interrupted" in run.stdout
    assert "OUTPUT_TEST_PROPERTIES_PASS" in run.stdout
    samples=array.array("h",buf[0])
    if sys.byteorder!="little":samples.byteswap()
    left,right=samples[::2],samples[1::2]
    peak=max(map(abs,left),default=0)
    assert 1200<peak<2000,peak
    audible=sum(abs(x)>200 for x in left)
    assert 42000<audible<95000,audible
    assert len(left)==len(right)
    assert sum((x-y)**2 for x,y in zip(left,right))<len(left)*16
    print("HS_OUTPUT_TEST_REAL_PASS", "peak",peak,"audible_samples",audible)
finally:
    if rec and rec.poll() is None:rec.terminate();rec.wait(timeout=5)
    subprocess.run(["pactl","unload-module",mid],check=True)
    assert subprocess.check_output(["pactl","get-default-sink"],text=True).strip()==old
