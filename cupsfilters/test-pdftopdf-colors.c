//
// Color test for pdftopdf
//
// cfFilterPDFToPDF() must not add color profiles to pages which have none, or
// the same document prints in different colors, depending on the job options.
//
// Licensed under Apache License v2.0.  See the file "LICENSE" for more
// information.
//

#include "filter.h"
#include "libcups2-private.h"

#include <pdfio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <cups/cups.h>


static int				// O - 0 on success, 1 on failure
check(const char *resources,		// I - ColorSpace resources of the page
      const char *annots,		// I - Other entries of the page
      const char *option,		// I - Option which needs a new page
      bool       calibrated)		// I - Does the input have a DefaultRGB?
{
  static const char * const names[] = { "DefaultCMYK", "DefaultGray", "DefaultRGB" };
  char		in[1024],		// Input file name
		out[1024];		// Output file name
  int		infd,			// Input file
		outfd,			// Output file
		ret = 1;		// Return value
  char		doc[2048];		// Input document
  size_t	offsets[6];		// Object offsets
  int		len = 0;		// Length of document
  cf_filter_data_t data;		// Filter data
  pdfio_file_t	*pdf = NULL;		// Output document
  pdfio_dict_t	*cs;			// Color spaces of output page


  // Written by hand, as PDFio adds the profiles to its own pages, too
#define ADD(...) len += snprintf(doc + len, sizeof(doc) - (size_t)len, __VA_ARGS__)
  ADD("%%PDF-1.4\n");
  offsets[1] = (size_t)len;
  ADD("1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n");
  offsets[2] = (size_t)len;
  ADD("2 0 obj<</Type/Pages/Count 1/Kids[3 0 R]>>endobj\n");
  offsets[3] = (size_t)len;
  ADD("3 0 obj<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]"
      "/Resources<<%s>>/Contents 4 0 R%s>>endobj\n", resources, annots);
  offsets[4] = (size_t)len;
  ADD("4 0 obj<</Length 35>>stream\n0.1 0.1 0.1 rg 72 72 200 200 re f \nendstream endobj\n");
  offsets[5] = (size_t)len;
  ADD("5 0 obj<</Type/XObject/Subtype/Form/BBox[0 0 50 50]/Length 19>>stream\n"
      "0 g 0 0 50 50 re f\nendstream endobj\n");
  infd = len;
  ADD("xref\n0 6\n0000000000 65535 f \n");
  for (int i = 1; i < 6; i ++)
    ADD("%010u 00000 n \n", (unsigned)offsets[i]);
  ADD("trailer<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n", infd);

  if ((infd = cupsCreateTempFd(NULL, NULL, in, sizeof(in))) < 0)
    return (1);
  if ((outfd = cupsCreateTempFd(NULL, NULL, out, sizeof(out))) < 0)
  {
    close(infd);
    unlink(in);
    return (1);
  }

  if (write(infd, doc, (size_t)len) != len || lseek(infd, 0, SEEK_SET) != 0)
  {
    close(infd);
    close(outfd);
    goto done;
  }

  memset(&data, 0, sizeof(data));
  data.job_id             = 1;
  data.job_user           = "test";
  data.job_title          = "test";
  data.copies             = 1;
  data.content_type       = "application/pdf";
  data.final_content_type = "application/pdf";
  data.num_options        = cupsAddOption("number-up", option, 0, &data.options);

  // The filter closes both files
  if (cfFilterPDFToPDF(infd, outfd, 1, &data, NULL) ||
      (pdf = pdfioFileOpen(out, NULL, NULL, NULL, NULL)) == NULL)
  {
    fprintf(stderr, "FAIL: number-up=%s: no output\n", option);
    goto done;
  }

  ret = 0;
  cs  = pdfioDictGetDict(pdfioDictGetDict(pdfioObjGetDict(pdfioFileGetPage(pdf, 0)), "Resources"), "ColorSpace");

  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i ++)
  {
    const char	*name = pdfioDictGetName(cs, names[i]);
					// Device color space
    bool	has = pdfioDictGetType(cs, names[i]) != PDFIO_VALTYPE_NONE &&
		      (!name || strcmp(name + 6, names[i] + 7));
					// Is there a profile?

    if (has != (calibrated && i == 2))
    {
      fprintf(stderr, "FAIL: number-up=%s%s: %s is %s\n", option,
	      annots[0] ? " with annotation" : "", names[i],
	      has ? "calibrated" : "lost");
      ret = 1;
    }
  }

  done:

  pdfioFileClose(pdf);
  cupsFreeOptions(data.num_options, data.options);
  unlink(in);
  unlink(out);

  return (ret);
}


int					// O - Exit status
main(void)
{
  const char	*calrgb = "/ColorSpace<</DefaultRGB[/CalRGB<</WhitePoint[0.95 1 1.09]>>]>>",
		*annot = "/Annots[<</Type/Annot/Subtype/Stamp/F 4/Rect[72 400 122 450]/AP<</N 5 0 R>>>>]";
  int		errors = 0;		// Number of failures


  errors += check("", "", "1", false);
  errors += check("", "", "2", false);
  errors += check("", annot, "1", false);
  errors += check(calrgb, "", "2", true);
  errors += check(calrgb, annot, "1", true);

  if (!errors)
    puts("PASS");

  return (errors ? 1 : 0);
}
