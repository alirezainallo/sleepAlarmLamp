Import('env')
import runpy
from pathlib import Path
root = Path(env.subst('$PROJECT_DIR'))
runpy.run_path(str(root / 'scripts/pack_panel.py'), run_name='__main__')
