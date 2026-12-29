#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: verifies the native Workbench against a catalog without changing the catalog
# project: project.x64base.runtime
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: python -B gui/uidef/verify_workbench.py [--catalog <dbf>] [--capture <file>]
# invoked_by: manual
"""Verify the native Workbench against a catalog without modifying that catalog.

--capture opens the native window briefly and saves its client view. Without it,
Windows smoke processes start hidden, except M1 and M2 focus/keyboard checks.
The result marker and process exit both
have to pass. Fresh temporary output paths prevent acceptance of stale proof.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=root / 'build/uidef-native')
    parser.add_argument('--catalog', type=Path, default=root / 'dottalkpp/data/workspaces/WORKSPACES.dbf')
    parser.add_argument('--capture', type=Path)
    parser.add_argument('--output-name', default='arctictalk_workbench')
    args = parser.parse_args()
    binary_dir = args.build_dir / 'Release' if os.name == 'nt' else args.build_dir
    suffix = '.exe' if os.name == 'nt' else ''
    workbench = binary_dir / (args.output_name + suffix)
    paths = [args.catalog, args.catalog.with_suffix('.dtx')]
    before = {str(p): digest(p) for p in paths if p.exists()}
    subprocess.run([sys.executable, '-B', str(root / 'gui/uidef/workbench_m1_test.py')], check=True, timeout=30)
    subprocess.run([str(binary_dir / ('uidef_catalog_test' + suffix))], check=True, timeout=30)
    session_proof = subprocess.run([str(binary_dir / ('uidef_session_test' + suffix))], check=True,
                                   timeout=60, capture_output=True, text=True)
    print(session_proof.stdout, end='', flush=True)
    if 'PASS workspace navigation:' not in session_proof.stdout:
        raise RuntimeError('Session test did not report its workspace-navigation proof marker')
    subprocess.run([str(binary_dir / ('uidef_save_test' + suffix))], check=True, timeout=60)
    memo_proof = subprocess.run([str(binary_dir / ('uidef_memo_image_test' + suffix))], check=True,
                                timeout=60, capture_output=True, text=True)
    print(memo_proof.stdout, end='', flush=True)
    if not memo_proof.stdout.startswith('PASS memo image:'):
        raise RuntimeError('Memo image test did not report its proof marker')
    store_proof = subprocess.run([str(binary_dir / ('uidef_store_image_test' + suffix))], check=True,
                                 timeout=60, capture_output=True, text=True)
    print(store_proof.stdout, end='', flush=True)
    if not store_proof.stdout.startswith('PASS store image:'):
        raise RuntimeError('Image storage test did not report its proof marker')
    store_sources = dict(line.split('=', 1) for line in store_proof.stdout.splitlines() if '=' in line)
    table_proof = subprocess.run([str(binary_dir / ('uidef_table_test' + suffix))], check=True, timeout=60,
                                 capture_output=True, text=True)
    print(table_proof.stdout, end='', flush=True)
    table_source = next(line.removeprefix('table_source=') for line in table_proof.stdout.splitlines()
                        if line.startswith('table_source='))
    nested_proof = subprocess.run([str(binary_dir / ('uidef_images_test' + suffix))], check=True, timeout=60,
                                  capture_output=True, text=True)
    print(nested_proof.stdout, end='', flush=True)
    if 'PASS image export:' not in nested_proof.stdout:
        raise RuntimeError('Image test did not report its export proof marker')
    nested_home = next(line.removeprefix('session_home=') for line in nested_proof.stdout.splitlines()
                       if line.startswith('session_home='))
    subprocess.run([str(binary_dir / ('uidef_images_test' + suffix)), '--catalog', str(args.catalog)], check=True, timeout=60)
    subprocess.run([str(binary_dir / ('uidef_catalog_test' + suffix)), '--catalog', str(args.catalog)],
                   check=True, timeout=30)
    paths_proof = subprocess.run([str(binary_dir / ('uidef_paths_test' + suffix))], check=True, timeout=60,
                                 capture_output=True, text=True)
    print(paths_proof.stdout, end='', flush=True)
    if not paths_proof.stdout.startswith('PASS paths:'):
        raise RuntimeError('Native path workflow proof missing')
    data_root = next(line.removeprefix('data_root=') for line in paths_proof.stdout.splitlines()
                     if line.startswith('data_root='))
    flow_catalog = next(line.removeprefix('catalog_flow=') for line in paths_proof.stdout.splitlines()
                        if line.startswith('catalog_flow='))
    if 'PASS catalog flow:' not in paths_proof.stdout:
        raise RuntimeError('Exact saved-version native proof missing')
    # Metadata page (metadata viewer M3, DQ-0093): the model proof, then the
    # page itself over the same two-family fixture snapshot.
    meta_proof = subprocess.run([str(binary_dir / ('uidef_metadata_test' + suffix)), '--keep'], check=True, timeout=60,
                                capture_output=True, text=True)
    print(meta_proof.stdout, end='', flush=True)
    if 'PASS workbench metadata model:' not in meta_proof.stdout:
        raise RuntimeError('Metadata model proof missing')
    meta_root = next(line.removeprefix('metadata_root=') for line in meta_proof.stdout.splitlines()
                     if line.startswith('metadata_root='))
    with tempfile.TemporaryDirectory(prefix='workbench-metadata-') as temp:
        report_path = Path(temp) / 'metadata.txt'
        startup = None
        if os.name == 'nt' and not args.capture:
            startup = subprocess.STARTUPINFO()
            startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            startup.wShowWindow = 0
        subprocess.run([str(workbench), '--data-root', meta_root, '--metadata-smoke', str(report_path)],
                       check=True, timeout=35, startupinfo=startup)
        report = report_path.read_text()
        print(report, end='', flush=True)
        for want in ('metadata_ok=1\n', 'families=2\n', 'tables=2\n', 'fields=2\n', 'tags=1\n', 'relations=1\n',
                     'display=1\n', 'rules=1\n'):
            if want not in report:
                raise RuntimeError('Metadata page smoke: expected ' + want.strip())
        # M3b: Show = House catalogs keeps the catalog family and adds the
        # identity row (V-g), which selects nothing.
        cat_path = Path(temp) / 'metadata-catalogs.txt'
        subprocess.run([str(workbench), '--data-root', meta_root, '--metadata-smoke', str(cat_path),
                        '--metadata-show', 'catalogs'], check=True, timeout=35, startupinfo=startup)
        cat_report = cat_path.read_text()
        for want in ('metadata_ok=1\n', 'show=House catalogs\n', 'families_listed=1\n', 'families=2\n', 'tables=1\n'):
            if want not in cat_report:
                raise RuntimeError('Metadata page smoke (house catalogs): expected ' + want.strip())
        print('house catalogs show: PASS', flush=True)
        # M4: Compare with the older dated copy (identical): 0 changes, and the
        # anomalies the model test plants (ENROLL has no fields).
        cmp_path = Path(temp) / 'metadata-compare.txt'
        subprocess.run([str(workbench), '--data-root', meta_root, '--metadata-smoke', str(cmp_path),
                        '--metadata-compare', '1'], check=True, timeout=35, startupinfo=startup)
        cmp_report = cmp_path.read_text()
        for want in ('metadata_ok=1\n', 'changes_total=0\n', ' changes since '):
            if want not in cmp_report:
                raise RuntimeError('Metadata page smoke (compare): expected ' + want.strip())
        if 'anomalies_total=0\n' in cmp_report:
            raise RuntimeError('Metadata page smoke (compare): expected anomalies in the fixture')
        print('compare and anomalies: PASS', flush=True)
        # M5b (DQ-0095): the page over a scratch x64base_sqld on a copy of the
        # Cascade x64 bundle. The test checks the server model against DESCRIBE
        # DATABASE, then keeps the server up for one page smoke.
        sqld = binary_dir / ('x64base_sqld' + suffix)
        if not sqld.exists():
            print('metadata over a server: SKIPPED (x64base_sqld not built in ' + str(binary_dir) + ')', flush=True)
        else:
            serve = subprocess.Popen([str(binary_dir / ('uidef_metadata_server_test' + suffix)), str(sqld), '--serve', '90'],
                                     stdout=subprocess.PIPE, text=True)
            settings = {}
            for line in serve.stdout:
                print(line, end='', flush=True)
                if '=' in line and line.split('=', 1)[0] in ('UIDEF_SERVER', 'UIDEF_SERVER_MEMBER', 'UIDEF_SERVER_TOKEN_FILE', 'STOP_FILE'):
                    key, value = line.rstrip('\n').split('=', 1)
                    settings[key] = value
                if 'STOP_FILE' in settings or line.startswith('FAIL') or line.startswith('PASS'):
                    break
            try:
                if 'STOP_FILE' not in settings:
                    raise RuntimeError('Metadata server test did not start its server')
                srv_path = Path(temp) / 'metadata-server.txt'
                env = dict(os.environ, **{k: v for k, v in settings.items() if k != 'STOP_FILE'})
                subprocess.run([str(workbench), '--data-root', meta_root, '--metadata-smoke', str(srv_path)],
                               check=True, timeout=60, startupinfo=startup, env=env)
                srv_report = srv_path.read_text()
                print(srv_report, end='', flush=True)
                for want in ('metadata_ok=1\n', 'families=1\n', 'tables=43\n', 'server=' + settings['UIDEF_SERVER'] + '\n'):
                    if want not in srv_report:
                        raise RuntimeError('Metadata page smoke (server): expected ' + want.strip())
            finally:
                if 'STOP_FILE' in settings:
                    Path(settings['STOP_FILE']).write_text('stop\n')
                rest = serve.communicate(timeout=60)[0]
                print(rest, end='', flush=True)
            if serve.returncode != 0 or 'PASS workbench metadata over the server' not in rest:
                raise RuntimeError('Metadata server test failed')
            print('metadata over a server: PASS', flush=True)
        if args.capture:
            for tab in ('fields', 'indexes', 'relations', 'provenance'):
                shutil.copyfile(report_path.with_name('metadata-' + tab + '.png'),
                                args.capture.with_stem(args.capture.stem + '-metadata-' + tab))
    shutil.rmtree(Path(meta_root).parent, ignore_errors=True)
    # TupTalk page (DQ-0069): the model proof adds two lines to a copy of
    # TUPTALK's contract; then the page itself has to show one of them, and fill
    # and run the others through its own controls.
    panel_proof = subprocess.run([str(binary_dir / ('uidef_command_panel_test' + suffix)), '--keep'], check=True,
                                 timeout=60, capture_output=True, text=True)
    print(panel_proof.stdout, end='', flush=True)
    if not panel_proof.stdout.startswith('PASS command panel:'):
        raise RuntimeError('TupTalk page model proof missing')
    panel = dict(line.split('=', 1) for line in panel_proof.stdout.splitlines() if '=' in line)
    with tempfile.TemporaryDirectory(prefix='workbench-panel-') as temp:
        report_path = Path(temp) / 'panel.txt'
        startup = None
        if os.name == 'nt' and not args.capture:
            startup = subprocess.STARTUPINFO()
            startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            startup.wShowWindow = 0
        subprocess.run([str(workbench), '--data-root', panel['panel_root'], '--panel-smoke', str(report_path),
                        '--panel-verb', panel['panel_verb']], check=True, timeout=35, startupinfo=startup)
        report = report_path.read_text()
        print(report, end='', flush=True)
        if not report.startswith('PASS ') or 'added_form_line=TUPTALK ZZTEST abc' not in report:
            raise RuntimeError('TupTalk page smoke failed')
        if args.capture:
            shutil.copyfile(report_path.with_name('panel.png'), args.capture.with_stem(args.capture.stem + '-tuptalk'))
            shutil.copyfile(report_path.with_name('panel-sibling.png'), args.capture.with_stem(args.capture.stem + '-tupexport'))
    shutil.rmtree(Path(panel['panel_root']).parent, ignore_errors=True)
    with tempfile.TemporaryDirectory(prefix='workbench-proof-') as temp:
        for mode in ('inspect', 'live-session', 'browse', 'edit', 'save', 'image', 'nested-image', 'memo-image', 'export-image', 'store-image', 'navigation', 'paths', 'loadview', 'openload', 'm1', 'catalog-flow', 'm3', 'chart', 'close-during-read'):
            result = Path(temp) / (mode + '.txt')
            catalog = Path(nested_home) / 'workspaces/WORKSPACES.dbf' if mode in ('nested-image', 'memo-image', 'export-image') else args.catalog
            command = [str(workbench), '--catalog', str(catalog),
                       '--smoke', str(result), '--private-session']
            capture = Path(temp) / 'window.png'
            if mode == 'close-during-read':
                command.append('--close-during-read')
            if mode == 'live-session':
                command.append('--live-smoke')
            if mode == 'browse':
                command += ['--browse-smoke', '--table-source', table_source]
            if mode == 'm3':
                command += ['--m3-smoke', '--table-source', table_source]
            if mode == 'edit':
                command += ['--edit-smoke', '--table-source', table_source]
            if mode == 'save':
                command += ['--save-smoke', '--table-source', table_source]
            if mode == 'image':
                command.append('--image-smoke')
            if mode == 'nested-image':
                command.append('--nested-smoke')
            if mode == 'memo-image':
                command.append('--memo-image-smoke')
            if mode == 'export-image':
                command.append('--export-image-smoke')
            if mode == 'store-image':
                command += ['--store-image-smoke', '--table-source', store_sources['memo_source'],
                            '--image-source', store_sources['image_source']]
            if mode == 'navigation':
                command += ['--navigation-smoke', '--table-source', table_source]
            if mode == 'chart':
                # Agent objects A2 (AIF-204): Agents > Chart table data runs AGENT MERMAID in the
                # session and opens its output window. The picture needs mermaid-cli and
                # DOTTALK_ALLOW_HOST_COMMANDS; without them the window shows the text (chart_png=0).
                command += ['--chart-smoke', '--table-source', table_source, '--chart-by', 'NAME']
            if mode == 'catalog-flow':
                command = [str(workbench), '--catalog', flow_catalog, '--private-session', '--catalog-flow-smoke',
                           '--table-source', str(Path(data_root) / 'dbf/button load/STUDENTS.dbf'), '--smoke', str(result)]
            if mode in ('paths', 'loadview', 'openload', 'm1'):
                command = [str(workbench), '--data-root', data_root,
                           '--smoke', str(result), '--' + mode + '-smoke']
            if mode != 'close-during-read' and args.capture:
                command += ['--capture', str(capture)]
            startup = None
            if os.name == 'nt' and mode not in ('m1', 'navigation', 'catalog-flow') and not (mode != 'close-during-read' and args.capture):
                startup = subprocess.STARTUPINFO()
                startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                startup.wShowWindow = 0
            subprocess.run(command, check=True, timeout=35, startupinfo=startup)
            report = result.read_text()
            print(report, end='', flush=True)
            if not report.startswith('PASS '):
                raise RuntimeError('Native smoke failed: ' + mode)
            if mode != 'close-during-read' and 'navigator_ok=1\n' not in report:
                raise RuntimeError('Navigator does not agree with engine snapshot: ' + mode)
            if mode == 'navigation' and ('navigation_steps=27\n' not in report or 'navigation_ok=1\n' not in report):
                raise RuntimeError('M2 tree/keyboard/context/stale-target proof did not complete')
            if mode == 'm3' and ('m3_steps=18\n' not in report or 'm3_ok=1\n' not in report):
                raise RuntimeError('M3 modal, record, memo and buffer proof did not complete')
            if mode == 'chart' and 'chart_ok=1\n' not in report:
                raise RuntimeError('Agents menu chart proof did not complete')
            if mode == 'catalog-flow' and ('catalog_flow_steps=5\n' not in report or 'catalog_flow_ok=1\n' not in report):
                raise RuntimeError('Direct catalog modal and field readback proof did not complete')
            if mode != 'close-during-read' and args.capture:
                destination = args.capture if mode == 'inspect' else args.capture.with_stem(args.capture.stem + '-' +
                    {'live-session': 'live', 'browse': 'browse', 'edit': 'edit', 'save': 'save', 'image': 'image', 'nested-image': 'nested', 'memo-image': 'memo-image', 'export-image': 'export', 'store-image': 'store', 'navigation': 'navigation', 'paths': 'paths', 'loadview': 'loadview', 'openload': 'openload', 'm1': 'm1', 'catalog-flow': 'catalog-flow', 'm3': 'm3', 'chart': 'chart'}[mode])
                shutil.copyfile(capture, destination)
                if mode == 'm1':
                    for form in ('NEW', 'OPEN', 'LOAD', 'SAVE', 'RUN'):
                        modal = capture.with_stem(capture.stem + '-modal-' + form)
                        shutil.copyfile(modal, args.capture.with_stem(args.capture.stem + '-modal-' + form))
                    shutil.copyfile(capture.with_stem(capture.stem + '-menus'), args.capture.with_stem(args.capture.stem + '-menus'))
                if mode == 'chart':
                    shutil.copyfile(capture.with_stem(capture.stem + '-chart'), args.capture.with_stem(args.capture.stem + '-chart-window'))
                if mode == 'catalog-flow':
                    for form in ('HYD', 'LOAD'):
                        shutil.copyfile(capture.with_stem(capture.stem + '-catalog-' + form),
                                        args.capture.with_stem(args.capture.stem + '-catalog-' + form))
    # DQ-0132/DQ-0133 (Workbench shared grids): the shared grid
    # (uidef_grid.hpp over uidef_data_session.hpp) is the default, so the
    # smokes above ran on it. Run the table smokes again on the old grid,
    # which stays behind --old-table-grid for one beta (ruling W2).
    with tempfile.TemporaryDirectory(prefix='workbench-old-grid-') as temp:
        for mode in ('browse', 'edit', 'save', 'm3'):
            result = Path(temp) / (mode + '.txt')
            command = [str(workbench), '--catalog', str(args.catalog), '--smoke', str(result), '--private-session',
                       '--' + mode + '-smoke', '--table-source', table_source, '--old-table-grid']
            startup = None
            if os.name == 'nt':
                startup = subprocess.STARTUPINFO()
                startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                startup.wShowWindow = 0
            subprocess.run(command, check=True, timeout=35, startupinfo=startup)
            report = result.read_text()
            print('old grid ' + mode + ': ' + report.splitlines()[0], flush=True)
            if not report.startswith('PASS '):
                print(report, end='', flush=True)
                raise RuntimeError('Native smoke failed with the old Table grid: ' + mode)
            if mode == 'm3' and ('m3_steps=18\n' not in report or 'm3_ok=1\n' not in report):
                raise RuntimeError('M3 proof did not complete with the old Table grid')
    after = {str(p): digest(p) for p in paths if p.exists()}
    if before != after:
        raise RuntimeError('Input catalog family changed during verification')
    print('PASS input SHA-256 unchanged')
    for path, sha in after.items():
        print(sha, path)
    print('binary_sha256=' + digest(workbench))


if __name__ == '__main__':
    main()
