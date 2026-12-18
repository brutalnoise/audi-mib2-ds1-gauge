package org.osgi.framework;
/** Compile-only stub (OSGi API): only what ds1keys uses. */
public interface BundleContext {
    ServiceReference[] getServiceReferences(String clazz, String filter) throws InvalidSyntaxException;
    Object getService(ServiceReference r);
}
