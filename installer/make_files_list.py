"""Rebuilds files.txt: every installed file, which Nexus download it comes from, and its SHA-256.
Usage: python make_files_list.py <game folder> <folder with the downloads>"""
import hashlib, os, subprocess, sys, tempfile, zipfile
HERE = os.path.dirname(os.path.abspath(__file__))
# Nexus mod id, file id, name, start of the downloaded file's name
MODS = [(1,1876,"Mewtator","Mewtator 1 "),(218,1738,"Mewjector","Release 218 "),(526,1731,"Improved Inventory","Improved Inventory 526"),
 (341,1582,"Quick-Cleanup","QuickCleanup"),(378,1584,"Trailblazer","Trailblazer"),(421,0,"Furniture Sale (co-op fixed)","FurnitureSale 1.1.3 (co-op"),
 (512,1616,"Mewlinks","Mewlinks"),(44,1861,"Show Set Bonuses - Indicators","(RECOMMENDED) Show Set"),(350,1478,"Event Compendium","Event Compendium"),
 (544,1718,"Collar Menu Extender","Collar Menu Extender"),(240,1758,"Commander Class V2 - Full Colour","Commander Class"),(456,1642,"Tactician Collar","Tactician"),
 (136,1835,"New Disorders","NewDisorders"),(24,42,"Less Cats (half)","Less Cats"),(9,355,"Bigger Storage Early","Bigger Storage"),(34,54,"Better Furniture","Better Furt"),
 (19,518,"No Breaking Items","No Breaking"),(536,1683,"Guaranteed Boss Loot","Guaranteed Boss"),(161,501,"Better Loot","Better Loot"),(78,212,"Easier Sets","EasierSets"),
 (31,826,"Reroll Level ups x3","Rerollx3-31-2-1774830968.zip"),(448,1730,"Solo Leveling","Solo Leveling"),(489,1606,"MewCatPartFramework","MewCatPart"),
 (306,0,"Bigger Wallet (fixed)","Bigger Wallet 1.0.1")]   # file id 0: our fixed builds, not on Nexus
GENERATED = {"SoloLeveling.log","CollarMenuExtender_State.ini","cat_part_ranges.tsv","item_frame_ranges.tsv","config.json","modlist.txt","mewtator_dll_manifest.txt","mewtator_dll_manifest.txt.solo"}
sha = lambda p: hashlib.sha256(open(p,"rb").read()).hexdigest()
def walk(r):
    for d,_,fs in os.walk(r):
        for f in fs: yield os.path.join(d,f)
def main(game, dl):
    out, where = [], {}
    for n,(mid,fid,name,start) in enumerate(MODS):
        a = [x for x in os.listdir(dl) if x.startswith(start)]
        if len(a)!=1: sys.exit("expected one download for %s, found %r" % (name,a))
        p = os.path.join(dl,a[0]); out.append("\t".join(["A",str(mid),str(fid),name,str(os.path.getsize(p)),sha(p)]))
        with tempfile.TemporaryDirectory() as t:
            subprocess.check_call([r"C:\Windows\System32\tar.exe","-xf",p,"-C",t])
            for q in walk(t): where.setdefault(sha(q),[]).append((n,os.path.basename(q).lower(),os.path.relpath(q,t).lower()))
    payload = os.path.join(HERE,"..","payload"); own = {os.path.relpath(p,payload).lower() for p in walk(payload)}
    mods = [x.strip() for x in open(os.path.join(payload,"Mewtator","mods","modlist.txt")) if x.strip()]
    todo = [os.path.join(game,"version.dll")]
    todo += [p for p in walk(os.path.join(game,"Mewtator")) if not os.path.relpath(p,game).lower().startswith(("mewtator\\mods\\","mewtator\\logs\\"))]
    for m in mods: todo += list(walk(os.path.join(game,"Mewtator","mods",m)))
    for p in todo:
        rel = os.path.relpath(p,game)
        if os.path.basename(p) in GENERATED or rel.lower() in own: continue
        hits = where.get(sha(p)); 
        if not hits: sys.exit("not in any download: "+rel)
        same = [h for h in hits if h[1]==os.path.basename(p).lower()] or hits
        parts = rel.lower().split("\\")   # same file in two mods (e.g. one LICENSE): take the archive with this mod's folder
        if len(parts)>3 and parts[:2]==["mewtator","mods"]: same = [h for h in same if parts[2] in h[2].split(os.sep)] or same
        out.append("\t".join(["F",str(same[0][0]),rel,sha(p)]))
    old = os.path.join(HERE,"files.txt")   # keep the FFB Co-op line, which is written by hand
    if os.path.exists(old): out += [l.rstrip("\n") for l in open(old,encoding="utf-8") if l.startswith("C\t")]
    open(old,"w",encoding="utf-8",newline="\n").write("\n".join(out)+"\n")
    print(sum(l[0]=="A" for l in out),"downloads,",sum(l[0]=="F" for l in out),"files")
main(*sys.argv[1:])
