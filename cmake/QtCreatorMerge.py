#!/usr/bin/env python3
import os
import sys
import glob

print("\n=== [QtCreator Gen] Begin of merging project ===")
if len(sys.argv) < 4:
    print(f"[QtCreator Gen] Błąd: Too less args! Got: {len(sys.argv)-1}, expected: 3")
    print(f"[QtCreator Gen] Current args: {sys.argv}")
    sys.exit(1)

tmp_dir = sys.argv[1]
main_source_dir = sys.argv[2]
output_base = sys.argv[3]

out_files_path = f"{output_base}.files"
out_includes_path = f"{output_base}.includes"

all_sources = set()
all_includes = set()

# Looking for all base directory tags
dir_files = glob.glob(os.path.join(tmp_dir, '*.dir.raw'))
print(f"[QtCreator Gen] Found {len(dir_files)} targets.")

for dir_file in dir_files:
    target_name = os.path.basename(dir_file).replace('.dir.raw', '')
    
    with open(dir_file, 'r', encoding='utf-8') as f:
        tgt_dir = f.read().strip()
        
    raw_files_p = os.path.join(tmp_dir, f'{target_name}.files.raw')
    raw_incs_p = os.path.join(tmp_dir, f'{target_name}.includes.raw')
    
    print(f"\n--> Processing target: [{target_name}] (Dir: {tgt_dir})")
    
    # 1. Processing of source files (.files)
    if os.path.exists(raw_files_p):
        added_src_count = 0
        with open(raw_files_p, 'r', encoding='utf-8') as f:
            for line in f:
                line = line.strip()
                if not line or '$<' in line: 
                    continue
                
                # Building an absolute file path
                if not os.path.isabs(line):
                    abs_line = os.path.abspath(os.path.join(tgt_dir, line))
                else:
                    abs_line = os.path.abspath(line)
                
                # Convert the absolute path to relative on against to directory of project file
                rel = os.path.relpath(abs_line, main_source_dir)
                
                # Allowing to '..'
                all_sources.add(rel)
                added_src_count += 1
        print(f"    [FILES] Successfully added: {added_src_count}")
    else:
        print(f"    [FILES] No raw file found: {raw_files_p}")

    # 2. Processing of INCLUDE paths (.includes)
    if os.path.exists(raw_incs_p):
        added_inc_count = 0
        with open(raw_incs_p, 'r', encoding='utf-8') as f:
            for line in f:
                line = line.strip()
                if not line or any(k in line for k in ['$<', 'PUBLIC', 'PRIVATE', 'INTERFACE', 'BEFORE']): 
                    continue
                if not os.path.isabs(line):
                    line = os.path.abspath(os.path.join(tgt_dir, line))

                # Temporarily disabling the folder existence check in case CMake passes virtual paths
                all_includes.add(line)
                added_inc_count += 1
        print(f"    [INCLUDES] Successfully added: {added_inc_count}")

print("\n=== [QtCreator Gen] Trying to save result files ===")
if all_sources:
    old_content = None
    new_content = '\n'.join(sorted(list(all_sources))) + '\n' if all_sources else ""

    if os.path.exists(out_files_path):
        with open(out_files_path, 'r', encoding='utf-8') as f:
            old_content = f.read()

    if new_content != old_content:
        with open(out_files_path, 'w', encoding='utf-8') as f:
            f.write(new_content)
        print(f"[QtCreator Gen] Updated: Saved {len(all_sources)} unique files to {out_files_path}")
else:
    print(f"[QtCreator Gen] No changes detected in {os.path.basename(out_files_path)} – skipping write.")

if all_includes:
    old_content = None
    new_content = '\n'.join(sorted(list(all_includes))) + '\n' if all_sources else ""

    if os.path.exists(out_includes_path):
        with open(out_includes_path, 'w', encoding='utf-8') as f:
            old_content = f.write('\n'.join(sorted(list(all_includes))) + '\n')

    if new_content != old_content:
        with open(out_includes_path, 'w', encoding='utf-8') as f:
            f.write(new_content)
        print(f"[QtCreator Gen] Updated: Saved {len(all_includes)} unique files to {out_includes_path}")
else:
    print(f"[QtCreator Gen] No changes detected in {os.path.basename(out_includes_path)} – skipping write.")

print("=== [QtCreator Gen] Finish ===\n")

