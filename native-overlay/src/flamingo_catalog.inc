// Runtime trace + individual console reads: both returned 1 (2026-12-20).
    {1099602, 29182, "mg:1099602", "Cocaine Flamingo 119", 0x3276D786u, true, true},
    {1099607, 29182, "mg:1099607", "Cocaine Flamingo 124", 0xEE94206Du, true, true},
// 7.2O: trace and canonical getter returned 1 for each.
    {1099604, 29182, "mg:1099604", "Cocaine Flamingo 121", 0x6F3DCA03u, true, true},
    {1099542, 29182, "mg:1099542", "Cocaine Flamingo 59", 0x47CEE11Du, true, true},
    {1099561, 29182, "mg:1099561", "Cocaine Flamingo 78", 0x72DA1C61u, true, true},
// 7.2Q trace-backed trial: exact individual getter must return 1 at runtime.
    {1099603, 29182, "mg:1099603", "Cocaine Flamingo 120", 0xBEC6EC7Cu, false, true},
    {1099571, 29182, "mg:1099571", "Cocaine Flamingo 88", 0xEEEE5F12u, false, true},
    {1099578, 29182, "mg:1099578", "Cocaine Flamingo 95", 0x32ACF092u, false, true},
    {1099543, 29182, "mg:1099543", "Cocaine Flamingo 60", 0x702FB0BEu, false, true},
    {1099532, 29182, "mg:1099532", "Cocaine Flamingo 49", 0x92731DAEu, false, true},
    {1099575, 29182, "mg:1099575", "Cocaine Flamingo 92", 0xD91B37B4u, false, true},
// 7.2T: three same-session 0->1 pickup samples, group +1, individual runtime trial (not trace-backed seed).
    {1099562, 29182, "mg:1099562", "Cocaine Flamingo 79", 0x33081DAAu, false, true},
    {1099563, 29182, "mg:1099563", "Cocaine Flamingo 80", 0xC8CD460Au, false, true},
    {1099564, 29182, "mg:1099564", "Cocaine Flamingo 81", 0x3EDCB32Fu, false, true},
// 7.2V: ordered route partial corroboration, guarded trial only.
    {1099565, 29182, "mg:1099565", "Cocaine Flamingo 82", 0xF3499012u, false, true},
