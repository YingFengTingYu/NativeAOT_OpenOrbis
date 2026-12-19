using System.Reflection;
using System.Reflection.Metadata;
using System.Reflection.Metadata.Ecma335;
using System.Reflection.PortableExecutable;
using System.Text.Json;

if (args.Length != 1)
    throw new ArgumentException("Expected a path to the bindings assembly.");

// No Assembly.Load, reflection invocation, native resolver or module initializer.
using var stream = File.OpenRead(args[0]);
using var pe = new PEReader(stream);
var md = pe.GetMetadataReader();
var assembly = md.GetAssemblyDefinition();
string? targetFramework = null;
foreach (var handle in assembly.GetCustomAttributes())
{
    var attribute = md.GetCustomAttribute(handle);
    if (attribute.Constructor.Kind != HandleKind.MemberReference) continue;
    var ctor = md.GetMemberReference((MemberReferenceHandle)attribute.Constructor);
    if (ctor.Parent.Kind != HandleKind.TypeReference) continue;
    var type = md.GetTypeReference((TypeReferenceHandle)ctor.Parent);
    if (md.GetString(type.Namespace) != "System.Runtime.Versioning" ||
        md.GetString(type.Name) != "TargetFrameworkAttribute") continue;
    var value = md.GetBlobReader(attribute.Value);
    if (value.ReadUInt16() != 1) throw new BadImageFormatException("Bad framework attribute.");
    targetFramework = value.ReadSerializedString();
}

var imports = new List<object>();
foreach (var handle in md.MethodDefinitions)
{
    var method = md.GetMethodDefinition(handle);
    var import = method.GetImport();
    bool pinvoke = (method.Attributes & MethodAttributes.PinvokeImpl) != 0;
    if (!pinvoke && import.Module.IsNil) continue;
    var type = md.GetTypeDefinition(method.GetDeclaringType());
    const TypeAttributes staticClass = TypeAttributes.Abstract | TypeAttributes.Sealed;
    var convention = import.Attributes & MethodImportAttributes.CallingConventionMask;
    imports.Add(new
    {
        token = $"0x{MetadataTokens.GetToken(handle):X8}",
        @namespace = md.GetString(type.Namespace),
        @class = md.GetString(type.Name),
        method = md.GetString(method.Name),
        module = import.Module.IsNil ? "" : md.GetString(md.GetModuleReference(import.Module).Name),
        symbol = md.GetString(import.Name),
        publicStaticClass = (type.Attributes & TypeAttributes.VisibilityMask) == TypeAttributes.Public &&
                            (type.Attributes & staticClass) == staticClass,
        publicStaticMethod = (method.Attributes & MethodAttributes.MemberAccessMask) == MethodAttributes.Public &&
                             (method.Attributes & MethodAttributes.Static) != 0,
        external = pinvoke && !import.Module.IsNil && method.RelativeVirtualAddress == 0,
        exactSpelling = (import.Attributes & MethodImportAttributes.ExactSpelling) != 0,
        callingConvention = convention == MethodImportAttributes.CallingConventionCDecl ? "Cdecl" : convention.ToString(),
        signatureBlob = Convert.ToHexString(md.GetBlobBytes(method.Signature))
    });
}

Console.WriteLine(JsonSerializer.Serialize(new
{
    name = md.GetString(assembly.Name),
    version = assembly.Version.ToString(),
    targetFramework,
    ilOnly = (pe.PEHeaders.CorHeader!.Flags & CorFlags.ILOnly) != 0,
    imports
}));
