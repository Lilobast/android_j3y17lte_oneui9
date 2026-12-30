// DexMerge <in.dex> <patch.dex> <out.dex>: classes in patch.dex replace those of the same name in in.dex (all of them must exist, unless the 4th argument is "add")
import com.android.tools.smali.dexlib2.*; import com.android.tools.smali.dexlib2.iface.*; import com.android.tools.smali.dexlib2.writer.io.*; import com.android.tools.smali.dexlib2.writer.pool.*; import java.io.*; import java.util.*;
public class DexMerge { public static void main(String[] a) throws Exception {
  DexFile d=DexFileFactory.loadDexFile(new File(a[0]),null), p=DexFileFactory.loadDexFile(new File(a[1]),null);
  Map<String,ClassDef> m=new HashMap<>(); for(ClassDef c:p.getClasses()) m.put(c.getType(),c); int n=0,t=0;
  DexPool o=new DexPool(d.getOpcodes()); for(ClassDef c:d.getClasses()){ ClassDef r=m.remove(c.getType()); if(r!=null)n++; o.internClass(r!=null?r:c); t++; }
  if(a.length>3 && a[3].equals("add")) { for(ClassDef c:m.values()){ o.internClass(c); System.out.println("new "+c.getType()); } } else if(!m.isEmpty()) throw new Exception("not in the dex: "+m.keySet());
  o.writeTo(new FileDataStore(new File(a[2]))); System.out.println("replaced "+n+" of "+t+" classes");
}}
