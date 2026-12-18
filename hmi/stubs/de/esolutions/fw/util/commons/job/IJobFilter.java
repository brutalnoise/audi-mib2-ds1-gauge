package de.esolutions.fw.util.commons.job;
/** Compile-only stub (lsd.jxe). */
public interface IJobFilter {
    IJobFilter getNext(); void setNext(IJobFilter n); void enqueue(Job j, int n); void dump(java.io.PrintStream p);
}
