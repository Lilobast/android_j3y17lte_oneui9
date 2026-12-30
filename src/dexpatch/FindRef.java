// FindRef <text> <dex...>: which methods refer to a class, method, field or string that contains <text>
import com.android.tools.smali.dexlib2.*; import com.android.tools.smali.dexlib2.iface.*; import com.android.tools.smali.dexlib2.iface.instruction.*; import java.io.*; import java.util.*;
public class FindRef { public static void main(String[] a) throws Exception {
  for(int i=1;i<a.length;i++) for(ClassDef c:DexFileFactory.loadDexFile(new File(a[i]),null).getClasses()) for(Method m:c.getMethods()) { MethodImplementation b=m.getImplementation(); if(b==null) continue; Set<String> s=new TreeSet<>();
    for(Instruction n:b.getInstructions()) if(n instanceof ReferenceInstruction){ String r=((ReferenceInstruction)n).getReference().toString(); if(r.contains(a[0])) s.add(r); }
    if(!s.isEmpty()) System.out.println(new File(a[i]).getName()+" "+c.getType()+"->"+m.getName()+"  "+s); } } }
