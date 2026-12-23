//
// Test that the image readers take the resolution from the file: rounded to
// whole pixels per inch, in the unit the file gives, and without letting
// Exif data which has no resolution hide the one in the image header.
//
// Copyright © 2026 by OpenPrinting.
//
// Licensed under Apache License v2.0.  See the file "LICENSE" for more
// information.
//

#include <config.h>
#include <cups/cups.h>
#include <cupsfilters/image.h>
#include <cupsfilters/libcups2-private.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef HAVE_LIBPNG
#  include <png.h>
#endif // HAVE_LIBPNG
#ifdef HAVE_LIBJPEG
#  include <jpeglib.h>
#endif // HAVE_LIBJPEG
#ifdef HAVE_LIBTIFF
#  include <tiffio.h>
#endif // HAVE_LIBTIFF


static unsigned char	pixels[8];	// One row of an 8x1 gray image
static int		failures = 0;	// Number of failures


//
// 'check()' - Read an image and compare its resolution.
//

static void
check(const char *name,			// I - Test name
      const char *filename,		// I - Image file
      int        expected)		// I - Expected pixels per inch
{
  cf_image_t	*img = cfImageOpen(filename, CF_IMAGE_WHITE, CF_IMAGE_WHITE, 100, 0, NULL);
					// Image
  int		xppi = img ? cfImageGetXPPI(img) : -1,
		yppi = img ? cfImageGetYPPI(img) : -1;
					// Resolution


  if (img)
    cfImageClose(img);

  if (xppi != expected || yppi != expected)
  {
    printf("FAIL: %s: %dx%d PPI, expected %d\n", name, xppi, yppi, expected);
    failures ++;
  }
  else
    printf("PASS: %s\n", name);
}


#ifdef HAVE_LIBPNG
//
// 'write_png()' - Write a PNG file.
//

static void
write_png(const char *filename,		// I - File to write
          unsigned   ppm)		// I - Pixels per meter
{
  FILE		*fp = fopen(filename, "wb");
					// File
  png_structp	pp = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
					// PNG writer
  png_infop	info = png_create_info_struct(pp);
					// PNG information


  png_init_io(pp, fp);
  png_set_IHDR(pp, info, 8, 1, 8, PNG_COLOR_TYPE_GRAY, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_set_pHYs(pp, info, ppm, ppm, PNG_RESOLUTION_METER);
  png_write_info(pp, info);
  png_write_row(pp, pixels);
  png_write_end(pp, info);
  png_destroy_write_struct(&pp, &info);
  fclose(fp);
}
#endif // HAVE_LIBPNG


#ifdef HAVE_LIBJPEG
//
// 'write_jpeg()' - Write a JPEG file.
//

static void
write_jpeg(const char *filename,	// I - File to write
           int        unit,		// I - JFIF density unit, 1 = inch, 2 = cm
           int        density,		// I - JFIF density
           int        exif_unit)	// I - Exif resolution 236.22 with this
					//     unit, 0 = Exif data without a
					//     resolution, -1 = no Exif data
{
  struct jpeg_compress_struct cinfo;	// Compressor
  struct jpeg_error_mgr	jerr;		// Error handler
  JSAMPROW		row = pixels;	// Pointer to the row
  FILE			*fp = fopen(filename, "wb");
					// File
  static const unsigned char no_res[] =	// Orientation = 1
  {
    'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1,
    0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, 1, 0, 0,
    0, 0, 0, 0
  };
  unsigned char		res[] =		// Resolution = 23622/100 and unit
  {
    'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 3,
    0x01, 0x1a, 0, 5, 0, 0, 0, 1, 0, 0, 0, 50,
    0x01, 0x1b, 0, 5, 0, 0, 0, 1, 0, 0, 0, 50,
    0x01, 0x28, 0, 3, 0, 0, 0, 1, 0, 0, 0, 0,
    0, 0, 0, 0,
    0, 0, 0x5c, 0x46, 0, 0, 0, 100
  };


  cinfo.err = jpeg_std_error(&jerr);
  jpeg_create_compress(&cinfo);
  jpeg_stdio_dest(&cinfo, fp);

  cinfo.image_width      = 8;
  cinfo.image_height     = 1;
  cinfo.input_components = 1;
  cinfo.in_color_space   = JCS_GRAYSCALE;

  jpeg_set_defaults(&cinfo);
  cinfo.density_unit = (UINT8)unit;
  cinfo.X_density    = (UINT16)density;
  cinfo.Y_density    = (UINT16)density;
  jpeg_start_compress(&cinfo, TRUE);

  if (exif_unit > 0)
  {
    res[49] = (unsigned char)exif_unit;
    jpeg_write_marker(&cinfo, JPEG_APP0 + 1, res, sizeof(res));
  }
  else if (exif_unit == 0)
    jpeg_write_marker(&cinfo, JPEG_APP0 + 1, no_res, sizeof(no_res));

  jpeg_write_scanlines(&cinfo, &row, 1);
  jpeg_finish_compress(&cinfo);
  jpeg_destroy_compress(&cinfo);
  fclose(fp);
}
#endif // HAVE_LIBJPEG


#ifdef HAVE_LIBTIFF
//
// 'write_tiff()' - Write a TIFF file.
//

static void
write_tiff(const char *filename,	// I - File to write
           double     res,		// I - Resolution
           int        unit)		// I - Resolution unit
{
  TIFF	*tif = TIFFOpen(filename, "w");	// File


  TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, 8);
  TIFFSetField(tif, TIFFTAG_IMAGELENGTH, 1);
  TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 8);
  TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 1);
  TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, 1);
  TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISBLACK);
  TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
  TIFFSetField(tif, TIFFTAG_XRESOLUTION, res);
  TIFFSetField(tif, TIFFTAG_YRESOLUTION, res);
  TIFFSetField(tif, TIFFTAG_RESOLUTIONUNIT, unit);
  TIFFWriteScanline(tif, pixels, 0, 0);
  TIFFClose(tif);
}
#endif // HAVE_LIBTIFF


//
// 'main()' - Run the tests.
//

int					// O - Exit status
main(void)
{
  char	filename[1024];			// Scratch file
  int	fd;				// File descriptor


  if ((fd = cupsCreateTempFd(NULL, NULL, filename, sizeof(filename))) < 0)
  {
    perror("FAIL: unable to create a temporary file");
    return (1);
  }
  close(fd);

#ifdef HAVE_LIBPNG
  write_png(filename, 11811);
  check("PNG, 11811 pixels per meter", filename, 300);
  write_png(filename, 7992);
  check("PNG, 7992 pixels per meter", filename, 203);
#endif // HAVE_LIBPNG

#ifdef HAVE_LIBJPEG
  write_jpeg(filename, 1, 300, -1);
  check("JPEG, 300 per inch", filename, 300);
  write_jpeg(filename, 2, 118, -1);
  check("JPEG, 118 per cm", filename, 300);
#  ifdef HAVE_EXIF
  write_jpeg(filename, 1, 600, 0);
  check("JPEG, 600 per inch, Exif data without resolution", filename, 600);
  write_jpeg(filename, 1, 300, 2);
  check("JPEG, Exif 236.22 per inch", filename, 236);
  write_jpeg(filename, 1, 300, 3);
  check("JPEG, Exif 236.22 per cm", filename, 600);
#  endif // HAVE_EXIF
#endif // HAVE_LIBJPEG

#ifdef HAVE_LIBTIFF
  write_tiff(filename, 300.0, RESUNIT_INCH);
  check("TIFF, 300 per inch", filename, 300);
  write_tiff(filename, 118.11, RESUNIT_CENTIMETER);
  check("TIFF, 118.11 per cm", filename, 300);
#endif // HAVE_LIBTIFF

  unlink(filename);

  return (failures ? 1 : 0);
}
