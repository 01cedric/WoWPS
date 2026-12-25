#!/usr/bin/env python3
"""Run self-contained release checks; results do not certify PS4 hardware behavior."""
from __future__ import annotations
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

try:
    from tools.tests.release_process_runner import run_suite
except ModuleNotFoundError:
    from release_process_runner import run_suite

SUITES = {
    'sanitizer_toolchain': 'tools/tests/run_sanitizer_toolchain_tests.py',
    'arena_pending_roster': 'tools/tests/run_arena_pending_roster_tests.py',
    'arena_matchmaking_snapshot': 'tools/tests/run_arena_matchmaking_snapshot_tests.py',
    'arena_mmr_policy': 'tools/tests/run_local_arena_mmr_policy_tests.py',
    'arena_teams': 'tools/tests/run_local_arena_teams_tests.sh',
    'arena_team_ui': 'tools/tests/run_local_arena_team_ui_tests.sh',
    'arena_rating': 'tools/tests/run_local_arena_rating_tests.sh',
    'arena_pool': 'tools/tests/run_local_arena_pool_tests.sh',
    'arena_result_director': 'tools/tests/run_local_arena_result_director_tests.sh',
    'arena_result_host': 'tools/tests/run_local_arena_result_host_tests.sh',
    'arena_pool_lan': 'tools/tests/run_local_arena_pool_lan_tests.sh',
    'arathi_basin_rules': 'tools/tests/run_local_arathi_basin_tests.sh',
    'arathi_basin_rewards': 'tools/tests/run_local_ab_rewards_tests.sh',
    'arathi_basin_graveyard_policy': 'tools/tests/run_local_ab_graveyard_policy_tests.py',
    'arathi_basin_guide_layout': 'tools/tests/run_local_ab_spirit_guide_layout_tests.py',
    'arathi_basin_snapshot': 'tools/tests/run_local_arathi_basin_snapshot_tests.sh',
    'arathi_basin_host': 'tools/tests/run_local_arathi_basin_host_tests.sh',
    'arathi_basin_lan': 'tools/tests/run_local_arathi_basin_lan_tests.sh',
    'eye_of_the_storm_rules': 'tools/tests/run_local_eye_of_the_storm_tests.sh',
    'eye_of_the_storm_host': 'tools/tests/run_local_eye_of_the_storm_host_tests.sh',
    'strand_of_the_ancients_rules': 'tools/tests/run_local_strand_of_the_ancients_tests.sh',
    'strand_of_the_ancients_host': 'tools/tests/run_local_strand_of_the_ancients_host_tests.sh',
    'strand_of_the_ancients_snapshot': 'tools/tests/run_local_strand_of_the_ancients_snapshot_tests.sh',
    'isle_of_conquest_rules': 'tools/tests/run_local_isle_of_conquest_tests.sh',
    'isle_of_conquest_host': 'tools/tests/run_local_isle_of_conquest_host_tests.sh',
    'isle_of_conquest_snapshot': 'tools/tests/run_local_isle_of_conquest_snapshot_tests.sh',
    'wintergrasp_rules': 'tools/tests/run_local_wintergrasp_tests.sh',
    'wintergrasp_host': 'tools/tests/run_local_wintergrasp_host_tests.sh',
    'wintergrasp_vehicles': 'tools/tests/run_local_wintergrasp_vehicles_tests.sh',
    'alterac_valley_rules': 'tools/tests/run_local_alterac_valley_tests.sh',
    'alterac_valley_host': 'tools/tests/run_local_alterac_valley_host_tests.sh',
    'alterac_valley_snapshot': 'tools/tests/run_local_alterac_valley_snapshot_tests.sh',
    'battleground_catalog': 'tools/tests/test_battleground_catalog.py',
    'catalog_manifest': 'tools/tests/test_catalog_manifest.py',
    'dungeon_finder_rules': 'tools/tests/run_local_lfg_tests.sh',
    'dungeon_finder_data': 'tools/tests/run_local_lfg_dungeons_tests.sh',
    'dungeon_finder_host': 'tools/tests/run_local_lfg_director_tests.sh',
    'dungeon_finder_packets': 'tools/tests/run_local_lfg_packets_tests.sh',
    'calendar': 'tools/tests/run_local_calendar_tests.sh',
    'petitions_host': 'tools/tests/run_local_petitions_host_tests.sh',
    'vendor_extended_cost': 'tools/tests/run_local_vendor_extended_cost_tests.sh',
    'skinning': 'tools/tests/run_local_skinning_tests.sh',
    'bg_weekend': 'tools/tests/run_local_bg_weekend_tests.sh',
    'random_bg': 'tools/tests/run_local_random_bg_tests.sh',
    'lan_reconnect': 'tools/tests/run_local_lan_reconnect_tests.sh',
    'liquid_aura': 'tools/tests/run_local_liquid_aura_tests.sh',
    'holiday_dates': 'tools/tests/run_local_holiday_dates_tests.sh',
    'world_pvp': 'tools/tests/run_local_world_pvp_tests.sh',
    'dungeon_finder_gameplay': 'tools/tests/run_local_lfg_host_tests.sh',
    'wsg_aura': 'tools/tests/run_local_wsg_aura_tests.sh',
    'wsg_capacity': 'tools/tests/run_local_wsg_capacity_tests.sh',
    'wsg_installer': 'tools/tests/run_local_wsg_installer_tests.sh',
    'wsg_interrupt': 'tools/tests/run_local_wsg_interrupt_tests.sh',
    'wsg_objectives': 'tools/tests/run_local_wsg_objectives_tests.sh',
    'wsg_phase': 'tools/tests/run_local_wsg_phase_tests.sh',
    'wsg_snapshot_guards': 'tools/tests/run_local_wsg_snapshot_guards_tests.sh',
    'wsg_spell_import': 'tools/tests/run_local_wsg_spell_import_tests.sh',
    'gcc_runtime_object_cache': 'tools/tests/test_gcc_runtime_object_cache.py',
    'grass_readback': 'tools/tests/run_grass_readback_tests.py',
    'grass_uniform': 'tools/tests/run_grass_uniform_tests.py',
    'upload_publication': 'tools/tests/run_upload_publication_tests.py',
    'grass_mapping': 'tools/tests/run_grass_mapping_tests.py',
    'grass_batch': 'tools/tests/run_grass_batch_tests.py',
    'grass_retry': 'tools/tests/run_grass_retry_tests.py',
    'grass_upload': 'tools/tests/run_grass_upload_tests.py',
    'grass_scope_reset': 'tools/tests/run_grass_scope_reset_tests.py',
    'lighting_shader_pairs': 'tools/ps4/verify_shaders.py',
    'package_staging': 'tools/tests/package_staging_test.py',
    'm2_cutout_shader': 'tools/tests/run_m2_cutout_shader_tests.py',
    'blp_dxt5_alpha': 'tools/tests/run_blp_dxt5_alpha_tests.sh',
    'ground_recovery': 'tools/tests/run_ground_recovery_tests.py',
    'local_graveyard_sites': 'tools/tests/run_local_graveyard_sites_tests.sh',
    'local_wall_clock': 'tools/tests/run_local_wall_clock_tests.sh',
    'local_death_framexml': 'tools/tests/run_local_death_framexml_tests.sh',
    'local_ghost_presentation': 'tools/tests/local_ghost_presentation_test.py',
    'settings_access': 'tools/tests/run_settings_access_tests.py',
    'runic_power_units': 'tools/tests/run_local_runic_power_tests.sh',
    'package_validation_guard': 'tools/tests/test_pkg_validation.py',
    'disease_glyph_import': 'tools/tests/run_local_disease_glyph_import_tests.sh',
    'release_report_integrity': 'tools/tests/test_release_check_reporting.py',
    'release_process_ownership': 'tools/tests/test_release_process_runner.py',
    'rune_conversion_core': 'tools/tests/run_local_rune_conversion_tests.sh',
    'rune_projection_lan': 'tools/tests/run_local_rune_projection_lan_tests.sh',
    'go_animation_lan': 'tools/tests/run_local_go_animation_lan_tests.sh',
    'rune_aura': 'tools/tests/run_local_rune_aura_tests.sh',
    'owner_progress_budget': 'tools/tests/run_local_owner_progress_budget_tests.sh',
    'rune_activation': 'tools/tests/run_local_rune_activation_tests.sh',
    'rune_aura_snapshot': 'tools/tests/run_local_rune_aura_snapshot_tests.sh',
    'owner_aura_ui_duration': 'tools/tests/aura_ui_duration_test.py',
    'stat_aura_duration_snapshot': 'tools/tests/run_stat_aura_duration_snapshot_tests.sh',
    'permanent_linked_aura_login': 'tools/tests/run_permanent_linked_aura_login_tests.sh',
    'runtime_object_cache': 'tools/tests/test_runtime_object_cache.py',
    'linked_pair_capacity': 'tools/tests/run_linked_pair_capacity_tests.sh',
    'battleground_director': 'tools/tests/run_local_battleground_director_tests.sh',
    'battleground_snapshot': 'tools/tests/run_local_battleground_snapshot_tests.sh',
    'battleground_lan': 'tools/tests/run_local_battleground_lan_tests.sh',
    'battleground_import': 'tools/tests/run_local_battleground_import_tests.sh',
    'battleground_ui': 'tools/tests/run_local_battleground_ui_tests.py',
}

def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('output', type=Path)
    ap.add_argument('suites', nargs='*', help='Optional suite names; default is all release checks.')
    ap.add_argument('--timeout-seconds', type=int, default=900,
                    help='Bounded per-suite compile/test budget (1..3600, default 900).')
    args = ap.parse_args()
    if not 1 <= args.timeout_seconds <= 3600:
        ap.error('--timeout-seconds must be between 1 and 3600')
    unknown = set(args.suites) - SUITES.keys()
    if unknown:
        ap.error('Unknown suites: ' + ', '.join(sorted(unknown)))
    root = Path(__file__).resolve().parents[2]
    out = args.output.resolve()
    # A selective rerun must not overwrite the full-run manifest OR its logs.
    # Reusing old results would incorrectly certify code not retested this run.
    if args.suites:
        out = out / 'selected'
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env.setdefault('CXX', shutil.which('clang++') or shutil.which('c++') or 'c++')
    env.setdefault('CC', shutil.which('clang') or shutil.which('cc') or 'cc')
    env.setdefault('SANITIZE', '1')
    env.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
    env.setdefault('UBSAN_OPTIONS', 'halt_on_error=1')
    selected = list(dict.fromkeys(args.suites or SUITES))
    results = []
    def write_report():
        complete = len(results) == len(selected)
        staged = out / 'release-checks.json.tmp'
        staged.write_text(json.dumps({
            'release': (root / 'BUILD_VERSION').read_text().strip(),
            'scope': 'self-contained host checks, not hardware acceptance',
            'timeout_seconds': args.timeout_seconds,
            'requested_suites': selected, 'complete': complete,
            'passed': complete and all(x['status'] == 'passed' for x in results),
            'results': results}, indent=2) + '\n')
        staged.replace(out / 'release-checks.json')
    # Leave an explicitly incomplete current report if interrupted before the
    # first result, rather than silently retaining an older all-green report.
    write_report()
    for name in selected:
        script = root / SUITES[name]
        command = [sys.executable if script.suffix == '.py' else 'bash', str(script)]
        logfile = out / (name + '.log')
        try:
            with logfile.open('w') as log:
                process = run_suite(command, cwd=root, env=env,
                                    stdout=log, stderr=subprocess.STDOUT, timeout=args.timeout_seconds)
            code = process.returncode
        except (OSError, subprocess.TimeoutExpired) as error:
            with logfile.open('a') as log:
                log.write('\nHARNESS ERROR: ' + str(error) + '\n')
            code = 98
        text = logfile.read_text(errors='replace')
        sanitizer_error = 'ERROR: AddressSanitizer' in text or 'runtime error:' in text
        status = 'skipped' if code == 77 else ('passed' if code == 0 and not sanitizer_error else 'failed')
        item = {'suite': name, 'status': status, 'exit': code,
                'pass_groups': sum(line.startswith(('PASS ', 'PASS:')) for line in text.splitlines()),
                'sanitizer_error': sanitizer_error, 'log': logfile.name}
        results.append(item)
        write_report()
        print(json.dumps(item), flush=True)
        # Do not spend hours compiling gameplay with a toolchain that cannot
        # diagnose the negative controls. The remaining suites stay explicitly
        # unproven: write_report has already marked the short report incomplete.
        if name == 'sanitizer_toolchain' and status != 'passed':
            break
    return 1 if any(x['status'] == 'failed' for x in results) else 77 if any(x['status'] == 'skipped' for x in results) else 0

if __name__ == '__main__':
    raise SystemExit(main())
