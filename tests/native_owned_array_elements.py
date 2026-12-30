#!/usr/bin/env python3
"""Native typed array record adoption across caller/callee ownership regions."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

NODE = """define class Node as
  pub let int key = 7;
  pub val Array<int> child = new Array<int>();
end
"""
TREE = """define class Tree as
  pub val Array<Node> nodes = new Array<Node>();
  pub append(mut self)():void {
    self.nodes.add(new Node());
    return;
  }
end
"""
EXPLICIT = NODE.replace("child = new Array<int>();", "child;")
POSITIVE = {
    "cross-region": NODE + TREE + """pub fnc main():int {
        val Tree tree=new Tree();
        tree.nodes.add(new Node());
        tree.append();
        return tree.nodes.size + 40;
    }""",
    "explicit-transfer": EXPLICIT + TREE.replace("self.nodes.add(new Node());",
        "val Array<int> child = new Array<int>(); child.add(42); self.nodes.add(new Node(take! child));") +
        """pub fnc main():int {
        val Tree tree=new Tree();
        tree.nodes.add(new Node(new Array<int>()));
        tree.append();
        return tree.nodes.size + 40;
    }""",
    "flat-mutable-element": """define class Key as pub let int value=0; end
        pub fnc main():int {
          val Array<Key> values=new Array<Key>();
          values.add(new Key()); values.add(new Key());
          return values.size + 40;
        }""",
}
NEGATIVE = {
    "implicit-child-alias": EXPLICIT + """pub fnc main():int {
        val Array<Node> values=new Array<Node>();
        val Array<int> child=new Array<int>();
        values.add(new Node(child)); return 42;
    }""",
    "child-after-transfer": EXPLICIT + """pub fnc main():int {
        val Array<Node> values=new Array<Node>();
        val Array<int> child=new Array<int>();
        values.add(new Node(take! child)); child.add(42); return 42;
    }""", 
    "wrong-element-type": NODE + """pub fnc main():int {
        val Array<int> values=new Array<int>();
        values.add(new Node()); return 42;
    }""",
    "owning-copy-read": NODE + """pub fnc main():int {
        val Array<Node> values=new Array<Node>();
        values.add(new Node()); val Node alias=values.get(0); return 42;
    }""",
    "self-adoption": """define class Node as pub val Array<Node> children; end
        pub fnc main():int {
          val Array<Node> values=new Array<Node>();
          values.add(new Node(take! values)); return 42;
        }""",
}

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--compiler",required=True)
    parser.add_argument("--clang",required=True)
    parser.add_argument("--sanitize",action="store_true")
    args=parser.parse_args()
    root=Path(__file__).resolve().parents[1]
    runtime=root/"src/main/cpp/oreslang/runtime"
    flags=["-fsanitize=address,undefined","-fno-omit-frame-pointer"] if args.sanitize else []
    env=os.environ.copy()
    if args.sanitize:
        env["ASAN_OPTIONS"]="detect_leaks="+("1" if os.uname().sysname=="Linux" else "0")
        env["UBSAN_OPTIONS"]="halt_on_error=1"
    with tempfile.TemporaryDirectory(prefix="ores-owned-array-elements-") as directory:
        work=Path(directory)
        for name,source in {**POSITIVE,**NEGATIVE}.items():
            path=work/(name+".atto")
            path.write_text(source)
            compiled=subprocess.run([args.compiler,str(path)],capture_output=True,text=True,timeout=45)
            if name in NEGATIVE:
                assert compiled.returncode and not compiled.stdout.strip(),(name,compiled)
                print("PASS rejection",name)
                continue
            assert compiled.returncode==0 and compiled.stdout.strip(),(name,compiled.stderr)
            ir=work/(name+".ll")
            ir.write_text(compiled.stdout)
            for opt in ("-O0","-O2"):
                executable=work/(name+opt)
                subprocess.run([args.clang,opt,*flags,"-I",str(root/"src/main/cpp"),
                    str(ir),str(runtime/"NativeIntArrayRegion.c"),str(runtime/"NativeRecordRegion.c"),
                    "-o",str(executable)],check=True,timeout=45)
                executed=subprocess.run([str(executable)],env=env,capture_output=True,timeout=15)
                assert executed.returncode==42 and not executed.stdout and not executed.stderr,(name,opt,executed)
            print("PASS native",name)
if __name__=="__main__":
    main()
