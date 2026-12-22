package io.github.alextjy.luna.nearby;

import android.net.ConnectivityManager;
import android.net.InetAddresses;
import android.net.LinkProperties;
import android.net.Network;
import android.net.NetworkCapabilities;

import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.Socket;

/** Keep each foreground connection on the VPN that routed the paired computer. */
final class Tailnet implements AutoCloseable {
    private final ConnectivityManager connectivity;
    private final ConnectivityManager.NetworkCallback watch;

    static String address(CharSequence input) {
        return input.toString().trim().replace('。', '.').replace('．', '.');
    }

    static boolean validAddress(String address) {
        if (!address.startsWith("100.") || address.length() > 15) return false;
        String[] parts = address.split("\\.", -1);
        if (parts.length != 4) return false;
        for (String part : parts) {
            if (!part.matches("0|[1-9][0-9]{0,2}") || Integer.parseInt(part) > 255) return false;
        }
        int subnet = Integer.parseInt(parts[1]);
        int block = Integer.parseInt(parts[2]);
        // Tailscale reserves these ranges for services and ChromeOS.
        return subnet >= 64 && subnet <= 127 && !(subnet == 100 && (block == 0 || block == 100))
                && !(subnet == 115 && (block == 92 || block == 93));
    }

    Tailnet(ConnectivityManager connectivity, Socket socket, String address, int port) throws IOException {
        this.connectivity = connectivity;
        if (!validAddress(address)) throw new SecurityException();
        InetAddress target = InetAddresses.parseNumericAddress(address);
        Network network = connectivity.getActiveNetwork();
        if (network == null) throw new SecurityException();
        NetworkCapabilities caps = connectivity.getNetworkCapabilities(network);
        LinkProperties link = connectivity.getLinkProperties(network);
        if (caps == null || !caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN) || link == null
                || link.getLinkAddresses().stream().noneMatch(a -> validAddress(a.getAddress().getHostAddress()))
                || link.getRoutes().stream().noneMatch(route -> route.matches(target)))
            throw new SecurityException();
        watch = new ConnectivityManager.NetworkCallback() {
            @Override public void onAvailable(Network current) {
                if (!current.equals(network)) disconnect();
            }
            @Override public void onLost(Network lost) {
                if (lost.equals(network)) disconnect();
            }
            private void disconnect() {
                try {
                    socket.close();
                } catch (IOException ignored) {}
            }
        };
        connectivity.registerDefaultNetworkCallback(watch);
        try {
            network.bindSocket(socket);
            socket.connect(new InetSocketAddress(target, port), 5000);
            String local = socket.getLocalAddress().getHostAddress();
            if (!validAddress(local) || address.equals(local)) throw new SecurityException();
            socket.setTcpNoDelay(true);
        } catch (IOException | RuntimeException failure) {
            close();
            throw failure;
        }
    }

    @Override public void close() {
        connectivity.unregisterNetworkCallback(watch);
    }
}
