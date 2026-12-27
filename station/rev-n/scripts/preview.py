"""Create an offline, network-blocked preview from the firmware UI."""
from pathlib import Path
import sys
web=Path(__file__).resolve().parents[1]/'web'
s=(web/'station.html').read_text()
s=s.replace('<link rel="stylesheet" href="/station.css">','''<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; form-action 'none'; connect-src 'none'"><style>'''+(web/'station.css').read_text()+'</style>')
s=s.replace('<script src="/station.js" defer></script>','').replace('href="/advanced"','href="#"')
s=s.replace('</body>', '<script>\n'+(web/'sim.js').read_text()+'\n'+(web/'station.js').read_text()+'\n</script></body>')
Path(sys.argv[1] if len(sys.argv)>1 else 'W6CX_RevN_Preview.html').write_text(s)
