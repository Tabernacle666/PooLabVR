"""Read-only microphone route test; no recordings, game, LLM or ASR."""
import math
import queue
import re
import time
import array
import sounddevice as sd

def main():
    devices,apis=sd.query_devices(),sd.query_hostapis()
    inputs=[(i,d,apis[d["hostapi"]]["name"]) for i,d in enumerate(devices) if d["max_input_channels"]]
    candidates=[x for x in inputs if re.search(r"oculus|quest|meta",x[1]["name"],re.I) and re.search(r"microphone|\bmic\b",x[1]["name"],re.I)]
    candidates.sort(key=lambda x: ("WASAPI" not in x[2],x[0]))
    print("Entrees audio Windows:",flush=True)
    for i,d,api in inputs:
        print(f"  {i}: {d['name']} [{api}]",flush=True)
    if not candidates:
        print("Aucune entree Oculus/Quest trouvee.",flush=True)
        return
    print("\nGarde Quest Link actif et parle pendant les mesures. Aucun son n'est conserve.",flush=True)
    time.sleep(3)
    scores=[]
    for i,d,api in candidates:
        peak=0.;max_sample=0;count=0
        print(f"\nPARLE : {i} {api} / {d['name']}",flush=True)
        try:
            rate=int(d["default_samplerate"])
            blocks=queue.Queue(maxsize=100)
            def callback(indata,frames,time_info,status):
                try:blocks.put_nowait(bytes(indata))
                except queue.Full:pass
            # Callback mode also supports WDM-KS, which rejects blocking reads.
            with sd.RawInputStream(device=i,channels=1,samplerate=rate,dtype="int16",
                                   blocksize=max(1,rate//20),callback=callback,
                                   extra_settings=sd.WasapiSettings(exclusive=False) if "WASAPI" in api else None):
                start=time.monotonic()
                for sec in range(5):
                    window=0.
                    deadline=start+sec+1
                    while time.monotonic()<deadline:
                        try:raw=blocks.get(timeout=max(0.001,deadline-time.monotonic()))
                        except queue.Empty:break
                        pcm=array.array("h")
                        pcm.frombytes(raw)
                        if pcm:
                            rms=math.sqrt(sum((v/32768.)**2 for v in pcm)/len(pcm))
                            window=max(window,rms)
                            max_sample=max(max_sample,max(abs(v) for v in pcm))
                            count+=1
                    peak=max(peak,window)
                    print(f"  {sec+1}/5 RMS={window:.6f}",flush=True)
            if not count:
                print(f"ECHEC index={i}: aucun bloc recu",flush=True)
                continue
            print(f"RESULTAT index={i} API={api} RMS={peak:.6f} max_PCM={max_sample} blocs={count}",flush=True)
            scores.append((peak,i,api))
        except Exception as e:
            print(f"ECHEC index={i}: {e}",flush=True)
    if scores:
        peak,i,api=max(scores)
        if peak>=.0025:
            print(f"\nSignal significatif sur index={i} ({api}). Pour essayer dans OASIS :\nset OASIS_SOCIAL_MIC={i}\nrun.bat social",flush=True)
        else:
            print("\nAucune route Oculus testee ne depasse le seuil actuel. Verifier la jauge ENTREE Windows, le mute micro Quest et la liaison Link.",flush=True)
            print("Un volume de sortie maximal ne prouve pas que le signal du micro arrive au PC.",flush=True)
if __name__=="__main__":main()
