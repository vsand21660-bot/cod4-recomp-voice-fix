package com.mw2.recomp

import java.io.IOException
import java.io.InterruptedIOException
import java.net.ConnectException
import java.net.InetAddress
import java.net.NoRouteToHostException
import java.net.SocketTimeoutException
import java.net.UnknownHostException
import java.util.concurrent.ExecutionException
import java.util.concurrent.FutureTask
import java.util.concurrent.TimeUnit
import java.util.concurrent.TimeoutException
import kotlin.concurrent.thread

/**
 * A name lookup that is given up on after a while.
 *
 * HttpURLConnection's connect and read timeouts begin when the name has an
 * address, and the system's own lookup has no timeout the app can set: on a
 * Wi-Fi that was joined but carried nothing it ran 40 to 57 seconds before it
 * said no (a Retroid Flip 2 on Android 13, 4 December 2026), and whatever
 * waited for the fetch waited that long. The lookup is made on a thread of its
 * own, the caller waits for it as long as it is told to, and the thread is left
 * to end when the system lets it: a daemon, holding nothing.
 */
object NameLookup {

    /** The name has no address within the time it was given, or at all: nothing on this network answered. */
    class Down(message: String) : IOException(message)

    /** How long a fetch of the app's own waits for a name: a lookup that answers does so well inside this. */
    const val WITHIN_MS = 8_000L

    /**
     * The address [host] leads to, or [Down] when the lookup says no or has not answered in [withinMs].
     * [lookup] is the system's unless a test gives its own.
     */
    fun resolve(host: String, withinMs: Long = WITHIN_MS, lookup: (String) -> InetAddress = InetAddress::getByName): InetAddress {
        val task = FutureTask<InetAddress> { lookup(host) }
        thread(name = "name-lookup", isDaemon = true) { task.run() }
        try {
            return task.get(withinMs, TimeUnit.MILLISECONDS)
        } catch (_: TimeoutException) {
            task.cancel(true)
            throw Down("the name $host did not answer within ${withinMs / 1000.0} s")
        } catch (_: InterruptedException) {
            task.cancel(true)
            Thread.currentThread().interrupt()
            throw InterruptedIOException("waiting for the name $host was interrupted")
        } catch (error: ExecutionException) {
            val cause = error.cause
            if (cause is UnknownHostException) throw Down("no address for the name $host")
            throw cause as? IOException ?: IOException("the name $host could not be looked up: $cause", cause)
        }
    }

    /**
     * True when [error] says the network did not answer -- no address, no connection, no reply in time -- as
     * against a server that answered and said no (a 404, a file that is not the catalog's). What did not
     * answer a moment ago is not asked again by the next fetch of the same pass (DriverAuto.run).
     */
    fun down(error: Throwable): Boolean =
        error is Down || error is UnknownHostException || error is SocketTimeoutException ||
            error is ConnectException || error is NoRouteToHostException
}
