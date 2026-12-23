// Lists serialized fields (Unity 2.x rules) of every class in Assembly - CSharp.dll, base classes first.
using System; using System.IO; using System.Linq; using System.Collections.Generic;
using System.Reflection; using System.Reflection.Metadata; using System.Reflection.PortableExecutable; using System.Collections.Immutable;
class P : ISignatureTypeProvider<string,object> {
  MetadataReader r; public P(MetadataReader r){this.r=r;}
  public string GetArrayType(string e, ArrayShape s)=>e+"[]";
  public string GetByReferenceType(string e)=>e+"&";
  public string GetFunctionPointerType(MethodSignature<string> s)=>"fnptr";
  public string GetGenericInstantiation(string g, ImmutableArray<string> a)=>g+"<"+string.Join(",",a)+">";
  public string GetGenericMethodParameter(object c,int i)=>"!!"+i;
  public string GetGenericTypeParameter(object c,int i)=>"!"+i;
  public string GetModifiedType(string m,string u,bool req)=>u;
  public string GetPinnedType(string e)=>e;
  public string GetPointerType(string e)=>e+"*";
  public string GetPrimitiveType(PrimitiveTypeCode c)=>c.ToString();
  public string GetSZArrayType(string e)=>e+"[]";
  public string GetTypeFromDefinition(MetadataReader r,TypeDefinitionHandle h,byte k){var t=r.GetTypeDefinition(h);var n=r.GetString(t.Name); if(t.GetDeclaringType().IsNil)return n; return GetTypeFromDefinition(r,t.GetDeclaringType(),k)+"/"+n;}
  public string GetTypeFromReference(MetadataReader r,TypeReferenceHandle h,byte k){var t=r.GetTypeReference(h);var ns=r.GetString(t.Namespace);return (ns.Length>0?ns+".":"")+r.GetString(t.Name);}
  public string GetTypeFromSpecification(MetadataReader r,object c,TypeSpecificationHandle h,byte k)=>"spec";
  static void Main(string[] a){
    using var fs=File.OpenRead(a[0]); using var pe=new PEReader(fs); var r=pe.GetMetadataReader(); var p=new P(r);
    foreach(var th in r.TypeDefinitions){ var t=r.GetTypeDefinition(th);
      string bn=""; if(!t.BaseType.IsNil){ bn = t.BaseType.Kind==HandleKind.TypeReference? p.GetTypeFromReference(r,(TypeReferenceHandle)t.BaseType,0): t.BaseType.Kind==HandleKind.TypeDefinition? p.GetTypeFromDefinition(r,(TypeDefinitionHandle)t.BaseType,0):"spec"; }
      bool ser=(t.Attributes&TypeAttributes.Serializable)!=0;
      Console.WriteLine($"class {p.GetTypeFromDefinition(r,th,0)} : {bn} {(ser?"[Serializable]":"")} {(((t.Attributes&TypeAttributes.ClassSemanticsMask)==TypeAttributes.Interface)?"interface":"")}");
      foreach(var fh in t.GetFields()){ var f=r.GetFieldDefinition(fh); var fa=f.Attributes;
        if((fa&FieldAttributes.Static)!=0) continue;
        bool sf=f.GetCustomAttributes().Any(ch=>{var ca=r.GetCustomAttribute(ch); if(ca.Constructor.Kind!=HandleKind.MemberReference)return false; var mr=r.GetMemberReference((MemberReferenceHandle)ca.Constructor); if(mr.Parent.Kind!=HandleKind.TypeReference) return false; var n=r.GetString(r.GetTypeReference((TypeReferenceHandle)mr.Parent).Name); return n=="SerializeField"||n=="NonSerializedAttribute"&&false;});
        bool ns=(fa&FieldAttributes.NotSerialized)!=0;
        string acc=(fa&FieldAttributes.FieldAccessMask)==FieldAttributes.Public?"public":"private";
        Console.WriteLine($"  {acc}{(sf?" [SerializeField]":"")}{(ns?" [NonSerialized]":"")}{((fa&FieldAttributes.InitOnly)!=0?" readonly":"")} {f.DecodeSignature(p,null)} {r.GetString(f.Name)}");
      }
    }
  }
}
