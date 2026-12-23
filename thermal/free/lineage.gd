extends RefCounted

# A chamber ID alone is insufficient. Verify all 384 labels in the capture
# ledger so selecting an external trajectory never silently opens sample A.
static func matches(path:String,plan)->bool:
    if path.is_empty() or not FileAccess.file_exists(path.path_join("plan.txt")) or not DirAccess.dir_exists_absolute(path.path_join("input/1/origin/feed")):
        return false
    var ledger=FileAccess.open(path.path_join("parents.csv"),FileAccess.READ)
    if not ledger or ledger.get_length()>65536 or ledger.get_csv_line().size()!=8:
        return false
    for i in 96:
        var row=ledger.get_csv_line()
        if row.size()!=8 or int(row[0])!=i+1 or int(row[2])!=1+int(i/4) or int(row[3])!=plan.seeds[int(i/4)]:
            return false
        for j in 2:
            if int(row[4+j])!=plan.p[2*i+j] or int(row[6+j])!=plan.e[2*i+j]:
                return false
    return true

static func resolve(s,world)->String:
    if not world or world.plan.is_empty():return ""
    var path=world.origin
    if not DirAccess.dir_exists_absolute(path):path=path.get_base_dir()
    for dir in [path,s.source,s.trial.custom,s.trial.destination]:
        if matches(dir,world.plan):return dir
    var starts=s.base.get_base_dir().get_base_dir().path_join("ports/gallery/native/starts")
    if DirAccess.dir_exists_absolute(starts):
        for dir in DirAccess.get_directories_at(starts):
            if matches(starts.path_join(dir),world.plan):return starts.path_join(dir)
    # User-created charge runs are kept alongside the AXU files.
    if DirAccess.dir_exists_absolute(s.folder):
        for dir in DirAccess.get_directories_at(s.folder):
            if dir.begins_with("Charges-") and matches(s.folder.path_join(dir),world.plan):
                return s.folder.path_join(dir)
    return ""

static func packet(s)->String:
    var dir=s.quantum.file.get_base_dir()
    var sources=[s.physics.origin,s.physics.saved,s.saved]
    for j in 13:
        var key="demo" if j==0 else str(5000+j)
        sources.append(s.base.path_join("data/"+key+"-cool.axu"))
    for j in 3:
        for name in ["vacuum.axu","source.axu"]:
            sources.append(dir.path_join(name))
        dir=dir.get_base_dir()
    for f in sources:
        if f.get_extension().to_lower()!="axu" or not FileAccess.file_exists(f):continue
        var item=FileAccess.open(f,FileAccess.READ)
        if not item or item.get_length()<4 or item.get_length()>48000000:continue
        item.seek_end(-4)
        if item.get_32()!=s.quantum.source_crc:continue
        var model=s.recorder.new()
        if model.load_world(f) and model.plan.elapsed>=s.quantum.source_fs:return f
    return ""
