package de.esolutions.fw.util.commons.job;
/** Compile-only stub (lsd.jxe): enqueue() passes the job on to the next filter. */
public class BaseJobFilter implements IJobFilter {
    public void enqueue(Job j, int n) {}
    public IJobFilter getNext() { return null; }
    public void setNext(IJobFilter n) {}
    public void dump(java.io.PrintStream p) {}
}
