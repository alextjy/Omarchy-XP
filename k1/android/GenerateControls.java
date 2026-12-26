import java.awt.Color;
import java.awt.Graphics2D;
import java.awt.image.BufferedImage;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import javax.imageio.ImageIO;

/** Convert fixed XP controls into Android nine-patch assets at build time. */
final class GenerateControls {
    public static void main(String[] args) throws IOException {
        Path res = Path.of(args[0]);
        Path art = Path.of(args[1]);
        Path images = Files.createDirectories(res.resolve("drawable-mdpi"));
        for (String state : new String[]{"normal", "default", "hot", "down", "disabled"}) {
            BufferedImage face = ImageIO.read(art.resolve("button-" + state + ".png").toFile());
            // Keep the fixed 9 px vertical and 8 px horizontal frame.
            int width = face.getWidth(), height = face.getHeight();
            BufferedImage patch = new BufferedImage(width + 2, height + 2, BufferedImage.TYPE_INT_ARGB);
            Graphics2D graphics = patch.createGraphics();
            graphics.drawImage(face, 1, 1, null);
            graphics.dispose();
            for (int x = 9; x <= width - 8; ++x) patch.setRGB(x, 0, Color.BLACK.getRGB());
            for (int y = 10; y <= height - 9; ++y) patch.setRGB(0, y, Color.BLACK.getRGB());
            ImageIO.write(patch, "png", images.resolve("k1_button_" + state + ".9.png").toFile());
        }
        BufferedImage checks = ImageIO.read(art.resolve("checkbox.png").toFile());
        int side = checks.getWidth();
        ImageIO.write(checks.getSubimage(0, 0, side, side), "png", images.resolve("k1_unchecked.png").toFile());
        ImageIO.write(checks.getSubimage(0, 4 * side, side, side), "png", images.resolve("k1_checked.png").toFile());
    }
}
