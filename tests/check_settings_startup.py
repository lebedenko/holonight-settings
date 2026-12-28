# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Isolated, bounded production settings startup and window acceptance."""
import argparse
import os
from pathlib import Path
import re
import signal
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('executable', type=Path)
parser.add_argument('qml_root', type=Path)
parser.add_argument('mode', choices=['default', 'environment', 'command-line', 'configuration'])
parser.add_argument('--acceptance', action='store_true')
parser.add_argument('--compositor', default='labwc', choices=['hyprland', 'sway', 'labwc', 'unknown'])
parser.add_argument('--calendar', action='store_true')
parser.add_argument('--weather', action='store_true')
parser.add_argument('--forbid-qml-root', type=Path)
parser.add_argument('--evidence-dir', type=Path, default=os.environ.get('HOLONIGHT_CI_STARTUP_LOG_DIR'))
args = parser.parse_args()

with tempfile.TemporaryDirectory(prefix='uqc-settings-') as directory:
    root = Path(directory)
    env = os.environ.copy()
    for key in ('QT_QUICK_CONTROLS_STYLE', 'QT_QUICK_CONTROLS_CONF', 'QT_QUICK_CONTROLS_FALLBACK_STYLE',
                'QML_IMPORT_PATH', 'QML2_IMPORT_PATH', 'QT_PLUGIN_PATH', 'DBUS_SESSION_BUS_ADDRESS',
                'DBUS_STARTER_ADDRESS', 'DBUS_STARTER_BUS_TYPE', 'DESKTOP_STARTUP_ID', 'XDG_ACTIVATION_TOKEN'):
        env.pop(key, None)
    for name in ('config', 'cache', 'data', 'runtime', 'empty-path'):
        (root / name).mkdir(mode=0o700)
    for key in ('HYPRLAND_INSTANCE_SIGNATURE', 'SWAYSOCK', 'LABWC_PID'):
        env.pop(key, None)
    env['XDG_CURRENT_DESKTOP'] = args.compositor
    env['DBUS_SYSTEM_BUS_ADDRESS'] = 'unix:path=' + str(root / 'unavailable-system-bus')
    env.update(QT_QPA_PLATFORM='offscreen', QT_QPA_PLATFORMTHEME='', QT_STYLE_OVERRIDE='',
               QT_QUICK_BACKEND='software', QT_FORCE_STDERR_LOGGING='1', QML_IMPORT_TRACE='1',
               QT_LOGGING_RULES='*.debug=false;qt.qml.import.debug=true;*.warning=true;*.critical=true',
               HOLONIGHT_APPEARANCE_FILE=str(root / 'appearance.toml'),
               XDG_CONFIG_HOME=str(root / 'config'), XDG_CONFIG_DIRS=str(root / 'config'),
               XDG_DATA_HOME=str(root / 'data'), XDG_DATA_DIRS=str(root / 'data'),
               XDG_CACHE_HOME=str(root / 'cache'), XDG_RUNTIME_DIR=str(root / 'runtime'),
               PULSE_SERVER='unix:' + str(root / 'unavailable-audio'))
    if args.calendar:
        env['HOLONIGHT_CALENDAR_ACCEPTANCE'] = '1'
    if args.weather:
        env['HOLONIGHT_WEATHER_ACCEPTANCE'] = '1'
    command = [str(args.executable.resolve())]
    style = 'Holonight' if args.mode == 'default' else 'Fusion'
    if args.mode == 'environment':
        env['QT_QUICK_CONTROLS_STYLE'] = 'Fusion'
    elif args.mode == 'command-line':
        env['QT_QUICK_CONTROLS_STYLE'] = 'Holonight'
        command += ['-style', 'Fusion']
    elif args.mode == 'configuration':
        config = root / 'qtquickcontrols2.conf'
        config.write_text('[Controls]\nStyle=Fusion\n')
        env['QT_QUICK_CONTROLS_CONF'] = str(config)

    if args.acceptance:
        # Profile uses named icons even when AccountsService is unavailable.
        icons = root / 'data/icons'
        icons.mkdir()
        for name in ('go-next-symbolic', 'system-lock-screen-symbolic', 'avatar-default-symbolic'):
            (icons / f'{name}.svg').write_text(
                '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16"><circle cx="8" cy="8" r="6"/></svg>')
        helper = root / 'empty-path/holonight-shortcut'
        helper.write_text("""#!/bin/sh
[ "$1" = applications ] || exit 1
echo '[{"id":"test.desktop","name":"Test Application"},{"id":"sample.desktop","name":"Sample Editor"}]'
""")
        helper.chmod(0o700)
        adapter = root / 'empty-path/holonight-appearance-adapter'
        adapter.write_text("""#!/bin/sh
case "$1" in
  capabilities) echo '{"operation":"capabilities","protocol_version":1,"success":true,"capabilities":["labwc-titlebar"]}' ;;
  labwc-titlebar-get) echo '{"operation":"labwc-titlebar-get","protocol_version":1,"success":true,"result":"success","outputs":[{"name":"labwc/titlebar","status":"unchanged","apply_mode":"live"}],"titlebar":{"layout":"icon:iconify,max,close","path":"/fixture/rc.xml","editable":true}}' ;;
  *) exit 1 ;;
esac
""")
        adapter.chmod(0o700)

    # exec preserves the shell PID for /proc inspection and explicit termination,
    # while dbus-run-session owns and reaps a private daemon. The application
    # gets an isolated executable search path so even a regression cannot launch
    # the live native appearance adapter.
    pid_file = root / 'app.pid'
    command = ['dbus-run-session', '--', 'sh', '-c',
               'echo $$ > "$1"; shift; PATH="$1"; export PATH; shift; exec "$@"',
               'settings-check', str(pid_file), str(root / 'empty-path'), *command]
    if args.calendar:
        # The missing-keyring probe must never activate an installed Secret Service.
        bus = root / 'calendar-bus.conf'
        bus.write_text(f"""<busconfig><type>session</type><listen>unix:tmpdir={root}</listen>
<policy context="default"><allow send_destination="*"/><allow receive_sender="*"/>
<allow own="*"/></policy></busconfig>""")
        command.insert(1, f'--config-file={bus}')
    with (root / 'output.log').open('w+') as log:
        process = subprocess.Popen(command, env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            if args.acceptance:
                status = process.wait(timeout=30)
                log.seek(0)
                trace = log.read()
                assert status == 0 and 'ACCEPTANCE_OK' in trace, trace
                if not args.weather and not args.calendar:
                    assert trace.count('SCROLL_APPEARANCE_OK') == 2, 'Both Appearance visits must scroll'
                mappings = trace.split('MAPS_BEGIN\n')[1].split('MAPS_END')[0]
                assert all('PAGE ' + page in trace for page in
                           (('calendar',) if args.calendar else ('weather',) if args.weather else ('appearance', 'bar', 'weather', 'integrations', 'bluetooth', 'audio', 'trash', 'about'))), trace
            else:
                try:
                    status = process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    pid = int(pid_file.read_text())
                    mappings = Path(f'/proc/{pid}/maps').read_text()
                    os.kill(pid, signal.SIGTERM)
                    assert process.wait(timeout=5) in (-signal.SIGTERM, 128 + signal.SIGTERM), 'Unexpected exit after termination'
                else:
                    log.seek(0)
                    raise AssertionError(f'Premature startup exit {status}:\n{log.read()}')
                log.seek(0)
                trace = log.read()
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
            if args.evidence_dir:
                args.evidence_dir.mkdir(parents=True, exist_ok=True)
                evidence = args.evidence_dir / f'{args.executable.name}-{args.mode}.log'
                evidence.write_text((root / 'output.log').read_text())

    if args.forbid_qml_root:
        assert str(args.forbid_qml_root.resolve()) not in trace, 'Installed binary used build QML discovery'

    diagnostics = re.sub(r'MAPS_BEGIN\n.*?MAPS_END\n', '', trace, flags=re.S).splitlines()
    if args.calendar:
        diagnostics = [line for line in diagnostics if line not in (
            'holonight.calendar.credentials: Keyring lookup failed',
            'holonight.calendar.credentials: Secret Service unavailable: The name org.freedesktop.secrets was not provided by any .service files')]
    allowed_audio = 'holonight.audio.backend: PulseAudioBackend: pa_context_connect failed: Connection refused'
    errors = [line for line in diagnostics if line and not re.fullmatch(r'SHORTCUT_SEARCH_US [0-9]+', line) and not line.startswith(('qt.qml.import:', 'PAGE ', 'ORIGIN '))
              and line not in (allowed_audio, 'This plugin does not support raise()', 'ACCEPTANCE_OK',
                               'SCROLL_APPEARANCE_OK')]
    assert not errors, 'Unexpected diagnostics:\n' + '\n'.join(errors)
    style_path = '/Holonight/' if style == 'Holonight' else '/QtQuick/Controls/Fusion/'
    for control in ('Button', 'Switch', 'Slider'):
        assert re.search(r'resolveType: .* "Controls\.' + control + r'".*' +
                         re.escape(style_path + control + '.qml'), trace), trace
    modules = ['Core/libholonight_core_qml.so', 'Controls/libholonight_controls_qml.so',
               'impl/libholonight_impl_qml.so']
    if style == 'Holonight':
        modules.append('libholonight_qml.so')
    else:
        assert '/Holonight/libholonight_qml.so' not in mappings, 'Fusion loaded HoloNight style'
    for module in modules:
        suffix = '/Holonight/' + module
        paths = [line.split()[-1] for line in mappings.splitlines() if suffix in line]
        expected = str(args.qml_root.resolve()) + suffix
        assert paths and all(path == expected for path in paths), (expected, paths)
    if not args.acceptance:
        assert not (root / 'appearance.toml').exists(), 'Startup wrote appearance configuration'
        assert not list((root / 'config').rglob('*.toml')), 'Startup wrote product configuration'
    print(f'{args.executable.name}: {args.mode} selects {style}; window, QML and plugin evidence passed')
