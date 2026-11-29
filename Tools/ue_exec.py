"""Send Python code to the running UE editor (Python remote execution, localhost only).
Usage:  python ue_exec.py "unreal.log('hi')"      # inline code
        python ue_exec.py -f script.py            # run a file
"""
import sys, time
sys.path.insert(0, r"C:\Program Files\Epic Games\UE_5.8\Engine\Plugins\Experimental\PythonScriptPlugin\Content\Python")
import remote_execution as rx

def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "-f":
        code = open(sys.argv[2], encoding="utf-8").read()
    else:
        code = " ".join(sys.argv[1:])
    r = rx.RemoteExecution(); r.start()
    try:
        for _ in range(50):
            if r.remote_nodes: break
            time.sleep(0.1)
        if not r.remote_nodes:
            print("No running editor found (is UE5Game open?)"); sys.exit(2)
        r.open_command_connection(r.remote_nodes[0]["node_id"])
        res = r.run_command(code, exec_mode=rx.MODE_EXEC_FILE)
        for o in res.get("output", []):
            print(f"[{o['type']}] {o['output']}".rstrip())
        if not res.get("success"):
            print("FAILED:", res.get("result")); sys.exit(1)
    finally:
        r.stop()

if __name__ == "__main__":
    main()
