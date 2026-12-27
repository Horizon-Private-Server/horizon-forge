using System;

[AttributeUsage(AttributeTargets.Field)]
public sealed class CollapsedNameAttribute : Attribute
{
    public string Name { get; }

    public CollapsedNameAttribute(string name) => Name = name;
}
