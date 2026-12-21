import sys, statistics as st
p=sys.argv[1]
lines=open(p,encoding='utf-8',errors='replace').read().splitlines()
idxs=[i for i,l in enumerate(lines) if l.startswith('Flags,FrameTimelineVsyncId')]
hdr=[h.strip() for h in lines[idxs[1]].split(',')[:-1]]
rows=[]
for l in lines[idxs[1]+1:]:
    if not l or not l[0].isdigit():
        if rows: break
        continue
    parts=l.split(',')
    if len(parts)<23: continue
    rows.append([int(x) for x in parts[:23]])
def col(n): return hdr.index(n)
ms=1e6
def stats(name, vals):
    vals=[v/ms for v in vals]
    if not vals: print('%-28s EMPTY'%name); return
    sv=sorted(vals)
    print('%-28s med=%6.2f p75=%6.2f p90=%6.2f max=%6.2f n=%d'%(name, sv[len(sv)//2], sv[int(len(sv)*.75)], sv[int(len(sv)*.9)], sv[-1], len(sv)))
print('==',p,'frames',len(rows))
stats('Vnsync->HandleInput', [r[col('HandleInputStart')]-r[col('IntendedVsync')] for r in rows])
stats('UI work (HandleInput->SyncQ)', [r[col('SyncQueued')]-r[col('HandleInputStart')] for r in rows])
stats('SyncQ->SyncStart', [r[col('SyncStart')]-r[col('SyncQueued')] for r in rows])
stats('SyncStart->IssueDC', [r[col('IssueDrawCommandsStart')]-r[col('SyncStart')] for r in rows])
stats('IssueDC->SwapBuffers', [r[col('SwapBuffers')]-r[col('IssueDrawCommandsStart')] for r in rows])
stats('SwapBuffers->FrameComp', [r[col('FrameCompleted')]-r[col('SwapBuffers')] for r in rows])
stats('IntendedVsync->FrameComp', [r[col('FrameCompleted')]-r[col('IntendedVsync')] for r in rows])
stats('DequeueBufferDuration', [r[col('DequeueBufferDuration')] for r in rows])
stats('QueueBufferDuration', [r[col('QueueBufferDuration')] for r in rows])
stats('DeadlineMiss (FrameComp-FDeadline)', [r[col('FrameCompleted')]-r[col('FrameDeadline')] for r in rows])
# throughput: frames per second from FrameCompleted span
fc=[r[col('FrameCompleted')] for r in rows]
if len(fc)>1:
    span=(fc[-1]-fc[0])/1e9
    print('FrameCompleted span %.2fs -> %.1f fps'%(span,(len(fc)-1)/span))
# intended vsync span
iv=[r[col('IntendedVsync')] for r in rows]
if len(iv)>1:
    span=(iv[-1]-iv[0])/1e9
    print('IntendedVsync span %.2fs -> %.1f fps'%(span,(len(iv)-1)/span))
# missed deadline count (>0)
miss=sum(1 for r in rows if r[col('FrameCompleted')]>r[col('FrameDeadline')])
print('missed deadline count',miss,'/',len(rows))
