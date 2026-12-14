"""On-board diagnostic latency/display/recording regression. Synthetic != speech accuracy."""
from __future__ import annotations
import argparse
import json
import math
from pathlib import Path
import re
import statistics
import sys
import time
import serial

ROOT = Path(__file__).resolve().parents[1]
BENCH = re.compile(r"BENCH (?P<fields>[^\r\n]+)")
STATUS = re.compile(r"VOICE_STATUS (?P<fields>[^\r\n]+)")

def fields(text):
    return {key: int(value) for key, value in re.findall(r"(\w+)=(\d+)", text)}

def distribution(values):
    if not values: return None
    values = sorted(values)
    return {"n":len(values), "min":values[0], "median":statistics.median(values),
            "p95":values[max(0, math.ceil(len(values)*.95)-1)], "max":values[-1]}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port',default='COM13')
    parser.add_argument('--output',required=True)
    parser.add_argument('--duration',type=float,default=32)
    parser.add_argument('--stress',action='store_true')
    parser.add_argument('--clips',type=int,default=2)
    parser.add_argument('--expect-placeholder',action='store_true',help='Verify normal firmware with no trained model; predictions are not expected.')
    args=parser.parse_args()
    if not math.isfinite(args.duration) or args.duration <= 0 or args.clips < 0: parser.error('positive duration and nonnegative clip count required')
    out=Path(args.output);out.mkdir(parents=True,exist_ok=False)
    connection=serial.Serial(port=None,baudrate=115200,timeout=.1)
    connection.dtr=False;connection.rts=False;connection.port=args.port
    deadline=time.monotonic()+12
    while True:
        try: connection.open();break
        except serial.SerialException:
            if time.monotonic()>=deadline:raise
            time.sleep(.25)
    raw=bytearray(); lines=[];pending=bytearray();events=[];acks=[];frame_started=None
    def consume(data):
        nonlocal frame_started
        raw.extend(data);pending.extend(data)
        while b'\n' in pending:
            end=pending.index(b'\n')+1
            text=bytes(pending[:end]).decode(errors='replace').strip();del pending[:end]
            lines.append(text)
            if 'frame acknowledged' in text and frame_started is not None:
                acks.append((time.monotonic()-frame_started)*1000);frame_started=None
    def send(command):
        nonlocal frame_started
        connection.write((command+'\n').encode());connection.flush()
        events.append({'at_monotonic':time.monotonic(),'command':command})
        frame_started=time.monotonic() if command in ('hello','grid','image') else None
    def listen(seconds,stress=False):
        end=time.monotonic()+seconds;next_command=time.monotonic()+.5;index=0
        commands=('hello','grid','image','dark','full')
        while time.monotonic()<end:
            consume(connection.read(connection.in_waiting or 1))
            if stress and time.monotonic()>=next_command:
                send(commands[index%len(commands)]);index+=1;next_command=time.monotonic()+.75
    clips=[];errors=[]
    try:
        send('voicestatus');send('recordstatus');listen(3)
        start_line=len(lines)
        listen(args.duration,args.stress)
        timed_lines=list(lines[start_line:])
        send('voicestatus');listen(.5)
        # The collector validates framing, sequence, exact length and whole-clip CRC.
        sys.path.insert(0,str(ROOT.with_name('voice_recog')))
        from voice_recog.collect import collect_one,save_recording
        for index in range(args.clips):
            try:
                recording=collect_one(connection,'noise',index+1,timeout=15)
                destination=save_recording(recording,out/'recordings',speaker_id='hardware_test',session_id='latency')
                clips.append(str(destination))
            except Exception as error:
                errors.append(f'{type(error).__name__}: {error}')
                listen(1)
        recovery_start = len(lines)
        listen(7)  # Fresh predictions must resume after recording/error invalidation.
        send('voicestatus');listen(.5)
    finally:
        connection.close()
        (out/'serial.log').write_bytes(raw)
        (out/'events.json').write_text(json.dumps(events,indent=2))
    measurements=[fields(match.group('fields')) for line in timed_lines if (match:=BENCH.search(line))]
    statuses=[fields(match.group('fields')) for line in lines if (match:=STATUS.search(line))]
    ages=[row['age_ms'] for row in measurements]
    ends=[row['sample_end'] for row in measurements]
    delta_samples=[b-a for a,b in zip(ends,ends[1:]) if b>a]
    report={
       'port':args.port,'duration_seconds':args.duration,'display_stress':args.stress,
       'expected_placeholder':args.expect_placeholder,
       'timing':{key:distribution([row[key] for row in measurements]) for key in ('feature_us','inference_us','age_ms','heap','largest')},
       'audio_window_stride_ms':distribution([n/16 for n in delta_samples]),
       'cache_frames':distribution([row['cache_frames'] for row in measurements if 'cache_frames' in row]),
       'window_count':len(measurements),'jobs_ok':sum(row.get('ok',0) for row in measurements),
       'statuses':statuses,'display_ack_count':sum('frame acknowledged' in line for line in timed_lines),
       'display_ack_host_ms':distribution(acks),
       'i2s_error_count':sum('I2S read failed' in line for line in lines),
       'display_error_count':sum('Display:' in line and ('failed' in line or 'could not' in line) for line in lines),
       'stale_result_count':sum('discarded stale' in line for line in timed_lines),
       'recordings':clips,'recording_errors':errors,
       'recovery_prediction_count':sum('BENCH ' in line for line in lines[recovery_start:]),
       'synthetic_is_speech_accuracy':False,
       'limitations':['Feature and inference timings are wall-clock times including task preemption.',
                      'Display acknowledgements do not establish visible pixel correctness.',
                      'Synthetic model latency is not speech accuracy or a trained-model end-to-end response benchmark.'],
    }
    (out/'metrics.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    model_ok = (bool(statuses) and all(row.get('model_bytes') == 0 and row.get('initialized') == 0 for row in statuses)) if args.expect_placeholder else bool(measurements)
    return 0 if model_ok and len(clips) == args.clips and not errors and not report['i2s_error_count'] and not report['display_error_count'] else 1

if __name__=='__main__':raise SystemExit(main())
