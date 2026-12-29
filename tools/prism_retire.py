"""Retire only the known, shared 1e7e25 Prisme work slot in Planète Lean."""
import os
import shutil
import world50_spatial as base

SLOT='1e7e25af79b46ff431094178831d618573cf79ba'
RECIPES=(SLOT,'a6c3b4fc9094eb29c73ac132f1e804fb02872e10','c21d754bfe9a76f7554199cc18a50964c1c77f14')

def retire(root,cache,stop):
    if not cache.is_dir():return
    job=cache/'jobs'/'prisme'/SLOT
    result=cache/'variants'/'prisme'/SLOT/'Prisme.gpu'
    tickets=[cache/f'variant-prisme-{tree}.pending' for tree in RECIPES]
    for path in (cache.parent,cache,job.parent.parent,job.parent,job,
                 result.parents[2],result.parents[1],result.parent):
        base.require(not path.is_symlink() and not getattr(path,'is_junction',lambda:False)(),
                     'Prisme : répertoire redirigé, annulation interrompue')
    if job.is_dir():
        with base.owner(job,'worker') as idle:pass
        if not idle and os.name=='nt':
            for ticket in tickets:stop(root,ticket)
        with base.owner(job,'worker') as stopped:
            base.require(stopped,'Ancien encodeur Prisme toujours actif')
            for ticket in tickets:ticket.unlink(missing_ok=True)
        shutil.rmtree(job)
    for ticket in tickets:
        ticket.unlink(missing_ok=True)
        ticket.with_suffix('.status').unlink(missing_ok=True)
    result.unlink(missing_ok=True)
