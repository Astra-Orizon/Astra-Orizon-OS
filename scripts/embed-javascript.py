"""Generate a C literal from Astra's browser API source for the guest build."""
import json
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text()
Path(sys.argv[2]).write_text('static const char astra_browser_api[] =\n' + json.dumps(source, ensure_ascii=True) + ';\n')
